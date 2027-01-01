"""Tests of tools/compare_retail on runs of tiny generated images."""

import argparse
import importlib.machinery
import importlib.util
import json
import os
import re
import struct
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
import zipfile
import zlib
from contextlib import redirect_stdout
from http.server import ThreadingHTTPServer
from io import StringIO
from pathlib import Path
from unittest import mock

TOOL = (
    Path(__file__).resolve().parents[2] / "tools" / "compare_retail" / "compare_retail"
)

LOADER = importlib.machinery.SourceFileLoader("compare_retail", str(TOOL))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def png(rgb: tuple[int, int, int]) -> bytes:
    """Returns a 2x2 PNG file of one color."""

    def chunk(kind: bytes, data: bytes) -> bytes:
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    rows = b"".join(b"\0" + bytes(rgb) * 2 for _ in range(2))
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", 2, 2, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(rows))
        + chunk(b"IEND", b"")
    )


def main(*argv: str) -> tuple[int, str]:
    out = StringIO()
    with redirect_stdout(out):
        status = MODULE.main([str(a) for a in argv])
    return status, out.getvalue()


class CompareRetailTest(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.dir = Path(temp.name).resolve()
        self.grid = self.dir / "grid"

    def add_pair(self, case: str, frame: int, retail: tuple, native: tuple) -> None:
        name = f"{frame:06d}.png"
        for side, color in (("retail/shots", retail), ("native/shots", native)):
            path = self.grid / case / side / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(png(color))
        if retail != native:
            delta = tuple(
                min(255, abs(a - b) * 8) for a, b in zip(retail, native, strict=True)
            )
            path = self.grid / case / "native" / "delta" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(png(delta))

    def write_tsv(self, case: str, lines: list[str]) -> None:
        tsv = self.grid / case / "native" / "shots.tsv"
        tsv.parent.mkdir(parents=True, exist_ok=True)
        tsv.write_text("frame\tdifferent_pixels\tmax_delta\n" + "".join(lines))

    def make_case(self, name: str, frames: int) -> Path:
        case = self.dir / "cases" / f"{name}.othtc"
        case.parent.mkdir(exist_ok=True)
        with zipfile.ZipFile(case, "w") as archive:
            archive.writestr("case.ini", f"[case]\ngame = th06\nframes = {frames}\n")
        return case

    def write_report(self, case: str, different: int) -> None:
        report = self.grid / case / "native" / "report.ini"
        report.parent.mkdir(parents=True, exist_ok=True)
        report.write_text(
            "[report]\nframes = 4\n\n[lockstep]\nframes = 4\n"
            f"different_frames = {different}\nmax_delta = 9\n"
        )

    def write_frames(self, case: str, lines: list[str]) -> None:
        tsv = self.grid / case / "native" / "frames.tsv"
        tsv.write_text(
            "frame\tdifferent_pixels\tmax_delta\ttotal_delta\tleft\ttop\tright\tbottom\n"
            + "".join(lines)
        )

    def make_run(self) -> None:
        """A grid of two cases: a differs at frames 1 to 3 and keeps the
        pair of frame 1; b, which predates frames.tsv, keeps frame 2."""
        self.write_report("a", 3)
        self.write_frames(
            "a",
            [
                "1\t4\t9\t36\t0\t0\t2\t2\n",
                "2\t1\t2\t2\t1\t1\t2\t2\n",
                "3\t2\t3\t6\t0\t0\t1\t2\n",
            ],
        )
        self.add_pair("a", 1, (0, 0, 0), (9, 0, 0))
        self.write_report("b", 1)
        self.write_tsv("b", ["0\t0\t0\n", "2\t4\t40\n", "3\t-1\t0\n"])
        self.add_pair("b", 2, (0, 0, 0), (0, 40, 0))

    def test_read_run_finds_frames_and_pairs_of_a_grid(self) -> None:
        self.make_run()
        cases = MODULE.read_run(self.grid)
        self.assertEqual(sorted(cases), ["a", "b"])
        self.assertTrue(cases["a"].complete)
        self.assertFalse(cases["b"].complete)
        self.assertEqual(sorted(cases["a"].pairs[1]), ["delta", "original", "port"])
        frames = MODULE.read_frames(cases["a"].frames)
        self.assertEqual(frames["f"], [1, 2, 3])
        self.assertEqual(frames["box"][1], [1, 1, 2, 2])
        # shots.tsv: only pairs that differ, and no bounds.
        kept = MODULE.read_frames(cases["b"].frames)
        self.assertEqual((kept["f"], kept["max"], kept["box"]), ([2], [40], [None]))

    def test_export_writes_one_flat_folder_that_reads_the_same(self) -> None:
        self.make_run()
        out = self.dir / "out"
        status, _ = main("export", out, self.grid)
        self.assertEqual(status, 0)
        flat = out / "grid"
        self.assertEqual([p for p in flat.iterdir() if p.is_dir()], [])
        self.assertTrue((flat / "a_000001_original.png").is_file())
        self.assertTrue(
            (flat / "b.frames.txt").read_text().startswith("# kept pairs only")
        )
        summary = (flat / "summary.txt").read_text().splitlines()
        self.assertEqual(summary[1].split("\t")[:3], ["a", "4", "3"])
        self.assertEqual(summary[2].split("\t")[-2:], ["1", "kept"])
        grid, copy = MODULE.read_run(self.grid), MODULE.read_run(flat)
        for name in ("a", "b"):
            self.assertEqual(copy[name].complete, grid[name].complete)
            self.assertEqual(sorted(copy[name].pairs), sorted(grid[name].pairs))
            self.assertEqual(
                MODULE.read_frames(copy[name].frames),
                MODULE.read_frames(grid[name].frames),
            )

    def test_export_again_replaces_only_the_cases_it_holds(self) -> None:
        self.make_run()
        self.write_report("a_en", 1)
        self.write_frames("a_en", ["1\t4\t9\t36\t0\t0\t2\t2\n"])
        self.add_pair("a_en", 1, (0, 0, 0), (9, 0, 0))
        out = self.dir / "out"
        main("export", out, self.grid)
        # The same run name again, with a fixed a that differs only at 3.
        self.grid = self.dir / "again" / "grid"
        self.write_report("a", 1)
        self.write_frames("a", ["3\t2\t3\t6\t0\t0\t1\t2\n"])
        self.add_pair("a", 3, (0, 0, 0), (3, 0, 0))
        status, _ = main("export", out, self.grid)
        self.assertEqual(status, 0)
        flat = out / "grid"
        self.assertEqual(sorted(flat.glob("a_0*")), sorted(flat.glob("a_000003_*")))
        self.assertTrue((flat / "a_en_000001_port.png").is_file())
        self.assertTrue((flat / "b_000002_port.png").is_file())
        summary = (flat / "summary.txt").read_text().splitlines()
        rows = [row.split("\t") for row in summary[1:]]
        want = [("a", "1"), ("a_en", "1"), ("b", "1")]
        self.assertEqual([(row[0], row[2]) for row in rows], want)

    def test_export_again_keeps_the_mtime_of_unchanged_files(self) -> None:
        self.make_run()
        out = self.dir / "out"
        main("export", out, self.grid)
        flat = out / "grid"
        old = 1_000_000_000
        for path in flat.iterdir():
            os.utime(path, (old, old))
        # Only the port's image of a's frame 1 changes.
        self.add_pair("a", 1, (0, 0, 0), (8, 0, 0))
        main("export", out, self.grid)
        changed = sorted(p.name for p in flat.iterdir() if p.stat().st_mtime != old)
        self.assertEqual(changed, ["a_000001_delta.png", "a_000001_port.png"])

    def test_summary_lists_the_cases_of_a_flat_folder(self) -> None:
        self.make_run()
        out = self.dir / "out"
        main("export", out, self.grid)
        flat = out / "grid"
        for path in flat.glob("b[._]*"):
            path.unlink()
        status, text = main("summary", flat)
        self.assertEqual((status, text.strip()), (0, f"{flat}: 1 cases"))
        rows = (flat / "summary.txt").read_text().splitlines()[1:]
        self.assertEqual([row.split("\t")[0] for row in rows], ["a"])

    def test_export_fails_on_a_folder_without_cases(self) -> None:
        self.grid.mkdir()
        with redirect_stdout(StringIO()), mock.patch("sys.stderr", StringIO()):
            self.assertEqual(
                MODULE.main(["export", str(self.dir / "out"), str(self.grid)]), 1
            )

    def test_view_answers_the_page_frames_and_images_only(self) -> None:
        self.make_run()
        server = ThreadingHTTPServer(("127.0.0.1", 0), MODULE.handler(self.grid))
        # A short poll interval: shutdown waits up to one.
        serve = threading.Thread(target=server.serve_forever, args=(0.01,), daemon=True)
        serve.start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        base = f"http://127.0.0.1:{server.server_address[1]}"

        def get(path: str) -> bytes:
            with urllib.request.urlopen(base + path) as reply:
                return reply.read()

        page = get("/").decode()
        info = json.loads(re.search(r"const RUN = (.*);\n", page).group(1))
        self.assertEqual([c["name"] for c in info["cases"]], ["a", "b"])
        self.assertEqual(info["cases"][0]["diff"], 3)
        self.assertNotIn("__", page)
        self.assertEqual(json.loads(get("/api/frames/a"))["f"], [1, 2, 3])
        kept = json.loads(get("/api/frames/a?kept=1"))
        self.assertEqual((kept["f"], kept["px"]), ([1], [4]))
        delta = self.grid / "a" / "native" / "delta" / "000001.png"
        self.assertEqual(get("/img/a/1/delta"), delta.read_bytes())
        for path in (
            "/img/a/2/delta",
            "/img/a/1/report.ini",
            "/img/..%2Fa/1/delta",
            "/api/frames/c",
        ):
            with self.assertRaises(urllib.error.HTTPError) as caught:
                get(path)
            self.assertEqual(caught.exception.code, 404)

    def test_run_runs_both_sides_in_parallel(self) -> None:
        short = self.make_case("short", 120)
        self.make_case("long", 4000)
        commands = []

        def popen(command, **kwargs):
            commands.append(command)
            out = Path(command[command.index("--out") + 1])
            (out / "work").mkdir(parents=True, exist_ok=True)
            if out.name == "native":
                (out / "report.ini").write_text(
                    "[lockstep]\nframes = 120\ndifferent_frames = 2\n"
                )
            proc = mock.Mock()
            proc.wait.return_value = 1 if out.name == "native" else 0
            return proc

        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "run",
                self.grid,
                self.dir / "cases",
                "--backend",
                "dosbox",
                "--data",
                self.dir,
            )
        self.assertEqual(status, 0)
        self.assertIn("2 cases, 0 failed", out)
        self.assertIn("short: 120 frames, 2 differ", out)
        retail_cmds = [c for c in commands if "--backend" in c]
        native_cmds = [c for c in commands if "--ring-out" in c]
        self.assertEqual(len(retail_cmds), 2)
        self.assertEqual(len(native_cmds), 2)
        self.assertTrue(any(str(short) in c for c in retail_cmds))
        self.assertFalse((self.grid / "short" / "native" / "work").exists())
        self.assertTrue((self.grid / "short.native.log").is_file())

    def test_run_with_frames_hands_both_sides_the_frames(self) -> None:
        self.make_case("short", 120)
        commands = []

        def popen(command, **kwargs):
            commands.append(command)
            out = Path(command[command.index("--out") + 1])
            out.mkdir(parents=True, exist_ok=True)
            if out.name == "native":
                (out / "report.ini").write_text(
                    "[lockstep]\nframes = 2\nsample = every:60\ndifferent_frames = 0\n"
                )
            proc = mock.Mock()
            proc.wait.return_value = 0
            return proc

        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "run",
                self.grid,
                self.dir / "cases",
                "--backend",
                "dosbox",
                "--data",
                self.dir,
                "--frames",
                "every:60",
            )
        self.assertEqual(status, 0)
        self.assertIn("short: 2 frames, 0 differ", out)
        retail, native = sorted(commands, key=lambda c: "--ring-out" in c)
        for command in (retail, native):
            self.assertEqual(command[command.index("--shots") + 1], "every:60")
        self.assertNotIn("--fast", retail)
        self.assertNotIn("--fast", native)

    def test_run_with_dump_draws_brings_both_sides_draws_to_the_flat_folder(
        self,
    ) -> None:
        self.make_case("short", 120)
        commands = []

        def popen(command, **kwargs):
            commands.append(command)
            out = Path(command[command.index("--out") + 1])
            out.mkdir(parents=True, exist_ok=True)
            (out / "draws.txt").write_text(f"{out.name}\n")
            if out.name == "native":
                (out / "report.ini").write_text(
                    "[lockstep]\nframes = 2\ndifferent_frames = 0\n"
                )
            proc = mock.Mock()
            proc.wait.return_value = 0
            return proc

        flat = self.dir / "flat"
        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, _ = main(
                "run",
                self.grid,
                self.dir / "cases",
                "--backend",
                "dosbox",
                "--data",
                self.dir,
                "--dump-draws",
                "60",
                "--flat",
                flat,
            )
        self.assertEqual(status, 0)
        for command in commands:
            self.assertEqual(command[command.index("--dump-draws") + 1], "60")
        for side in ("retail", "native"):
            draws = flat / "grid" / f"short.draws.{side}.txt"
            self.assertEqual(draws.read_text(), f"{side}\n")
        copy = MODULE.read_run(flat / "grid")
        self.assertEqual(sorted(copy["short"].draws), ["native", "retail"])

    def test_run_with_flat_also_writes_the_flat_folder(self) -> None:
        self.make_case("short", 120)

        def popen(command, **kwargs):
            out = Path(command[command.index("--out") + 1])
            (out / "work").mkdir(parents=True, exist_ok=True)
            if out.name == "native":
                (out / "report.ini").write_text(
                    "[lockstep]\nframes = 120\ndifferent_frames = 2\n"
                )
            proc = mock.Mock()
            proc.wait.return_value = 1 if out.name == "native" else 0
            return proc

        flat = self.dir / "flat"
        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "run",
                self.grid,
                self.dir / "cases",
                "--backend",
                "dosbox",
                "--data",
                self.dir,
                "--flat",
                flat,
            )
        self.assertEqual(status, 0)
        self.assertIn(f"{flat / 'grid'}: 1 cases", out)
        self.assertTrue((flat / "grid" / "short.report.ini").is_file())
        self.assertTrue((flat / "grid" / "summary.txt").is_file())

    def test_run_reports_a_failed_side(self) -> None:
        case = self.make_case("x", 10)

        def popen(command, **kwargs):
            proc = mock.Mock()
            proc.wait.return_value = 2 if "--backend" in command else 0
            return proc

        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "run",
                self.grid,
                case,
                "--backend",
                "dosbox",
                "--data",
                self.dir,
            )
        self.assertEqual(status, 1)
        self.assertIn("FAIL x: retail exit status 2", out)

    def test_run_fails_when_no_frames_compared(self) -> None:
        case = self.make_case("empty", 10)

        def popen(command, **kwargs):
            proc = mock.Mock()
            proc.wait.return_value = 1
            return proc

        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "run",
                self.grid,
                case,
                "--backend",
                "dosbox",
                "--data",
                self.dir,
            )
        self.assertEqual(status, 1)
        self.assertIn("FAIL empty: no frames compared", out)
        self.assertIn("1 cases, 1 failed", out)

    def test_run_fails_when_report_has_zero_frames(self) -> None:
        case = self.make_case("zero", 10)

        def popen(command, **kwargs):
            out = Path(command[command.index("--out") + 1])
            if out.name == "native":
                out.mkdir(parents=True, exist_ok=True)
                (out / "report.ini").write_text(
                    "[lockstep]\nframes = 0\ndifferent_frames = 0\n"
                )
            proc = mock.Mock()
            proc.wait.return_value = 0
            return proc

        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "run",
                self.grid,
                case,
                "--backend",
                "dosbox",
                "--data",
                self.dir,
            )
        self.assertEqual(status, 1)
        self.assertIn("FAIL zero: no frames compared", out)
        self.assertIn("1 cases, 1 failed", out)

    def fake_harness(self, command: list[str]) -> mock.Mock:
        """Plays the harness: a capture shoots frames 0 and 600 and skips 5
        calcs at frame 30, a stored compare reports 2 frames."""
        out = Path(command[command.index("--out") + 1])
        if "--stored" in command:
            out.mkdir(parents=True, exist_ok=True)
            (out / "report.ini").write_text(
                "[lockstep]\nframes = 2\ndifferent_frames = 1\n"
            )
        else:
            spec = command[command.index("--shots") + 1]
            if spec.startswith("@"):
                self.spec_text = Path(spec[1:]).read_text()
            (out / "shots").mkdir(parents=True)
            for frame in (0, 600):
                (out / "shots" / f"{frame:06d}.png").write_bytes(png((0, 0, 0)))
            calcs = Path(command[command.index("--calcs") + 1])
            calcs.write_text("# frame calcs\n30 5\n")
        proc = mock.Mock()
        proc.wait.return_value = 0
        return proc

    def capture(self, *extra: object) -> tuple[int, str, list[list[str]]]:
        commands = []

        def popen(command, **kwargs):
            commands.append(command)
            return self.fake_harness(command)

        (self.dir / "prefixes" / "0").mkdir(parents=True, exist_ok=True)
        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "capture",
                self.dir / "store",
                self.dir / "cases",
                "--data",
                self.dir,
                "--cases-dir",
                self.dir / "cases",
                "--prefixes",
                self.dir / "prefixes",
                *extra,
            )
        return status, out, commands

    def test_capture_stores_an_entry_and_skips_a_current_one(self) -> None:
        self.make_case("short", 1200)
        status, out, commands = self.capture()
        self.assertEqual(status, 0)
        self.assertIn("captured short: 2 frames, 5 calcs", out)
        entry = self.dir / "store" / "short"
        self.assertEqual((entry / "frames.txt").read_text(), "0\n600\n")
        self.assertEqual((entry / "calcs.txt").read_text(), "# frame calcs\n30 5\n")
        self.assertTrue((entry / "shots" / "000600.png").is_file())
        self.assertFalse((entry / "run").exists())
        store = (entry / "store.ini").read_text()
        self.assertIn("frames = every:600", store)
        self.assertIn("exe_sha1 = none", store)
        self.assertEqual(commands[0][commands[0].index("--shots") + 1], "every:600")
        status, out, commands = self.capture()
        self.assertIn("current short", out)
        self.assertEqual(commands, [])
        status, out, commands = self.capture("--frames", "every:300")
        self.assertIn("captured short", out)
        status, out, commands = self.capture("--frames", "every:300", "--force")
        self.assertIn("captured short", out)

    def test_capture_hands_a_long_frame_list_over_as_a_file(self) -> None:
        self.make_case("short", 1200)
        frames = ",".join(str(f) for f in range(0, 300000, 60))
        status, out, commands = self.capture("--frames", frames)
        self.assertEqual(status, 0)
        spec = commands[0][commands[0].index("--shots") + 1]
        self.assertTrue(spec.startswith("@"))
        self.assertEqual(self.spec_text.split(), frames.split(","))
        self.assertFalse((self.dir / "store" / "short" / "shots.txt").exists())

    def test_run_stored_compares_current_entries_and_skips_the_rest(self) -> None:
        self.make_case("current", 1200)
        stale = self.make_case("stale", 1200)
        self.capture()
        self.make_case("missing", 1200)
        with zipfile.ZipFile(stale, "a") as archive:
            archive.writestr("inputs.txt", "input 2 shoot\n")
        commands = []

        def popen(command, **kwargs):
            commands.append(command)
            return self.fake_harness(command)

        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "run",
                self.grid,
                self.dir / "cases",
                "--data",
                self.dir,
                "--cases-dir",
                self.dir / "cases",
                "--stored",
                self.dir / "store",
            )
        self.assertEqual(status, 0)
        self.assertIn("current: 2 frames, 1 differ", out)
        self.assertIn("SKIP missing: no entry", out)
        self.assertIn("is stale: case_sha256", out)
        self.assertIn("3 cases, 0 failed, 2 skipped", out)
        self.assertEqual(len(commands), 1)
        command = commands[0]
        entry = self.dir / "store" / "current"
        self.assertEqual(command[command.index("--stored") + 1], str(entry))
        self.assertEqual(
            command[command.index("--calcs") + 1], str(entry / "calcs.txt")
        )
        self.assertEqual(
            command[command.index("--shots") + 1], f"@{entry / 'frames.txt'}"
        )
        self.assertNotIn("--fast", command)

    def test_a_stored_compare_keeps_the_stored_shot_of_each_kept_pair(self) -> None:
        entry = self.dir / "store" / "case"
        (entry / "shots").mkdir(parents=True)
        for frame in ("000600", "001200"):
            (entry / "shots" / f"{frame}.png").write_bytes(frame.encode())
        out = self.dir / "grid" / "case"
        (out / "native" / "delta").mkdir(parents=True)
        (out / "native" / "delta" / "001200.png").write_bytes(b"delta")

        MODULE.copy_stored_originals(entry, out)

        shots = out / "retail" / "shots"
        self.assertEqual(sorted(p.name for p in shots.iterdir()), ["001200.png"])
        self.assertEqual((shots / "001200.png").read_bytes(), b"001200")


class LockstepRetriedTest(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.args = argparse.Namespace(grid=Path(temp.name), retries=2)

    def run_tries(self, lines: list[str]) -> tuple[str, mock.Mock]:
        def one_try(*_args: object) -> str:
            for side in MODULE.SIDES:
                (self.args.grid / f"a.{side}.log").write_text(str(run.call_count))
            return lines[run.call_count - 1]

        with mock.patch.object(MODULE, "lockstep_case", side_effect=one_try) as run:
            line = MODULE.lockstep_retried(self.args, Path("a.othtc"), "a", 0, {})
        return line, run

    def test_runs_a_case_that_passes_once(self) -> None:
        line, run = self.run_tries(["a: 7 frames, 0 differ, 5 fps"])

        self.assertEqual(line, "a: 7 frames, 0 differ, 5 fps")
        self.assertEqual(run.call_count, 1)

    def test_runs_a_failed_case_again_and_keeps_its_logs(self) -> None:
        line, run = self.run_tries(["FAIL a: retail exit status 2", "a: 7 frames"])

        self.assertEqual(line, "a: 7 frames (try 2)")
        self.assertEqual(run.call_count, 2)
        self.assertEqual((self.args.grid / "a.retail.try1.log").read_text(), "1")
        self.assertEqual((self.args.grid / "a.native.log").read_text(), "2")

    def test_gives_up_after_the_retries(self) -> None:
        line, run = self.run_tries(["FAIL a: x"] * 3)

        self.assertEqual(line, "FAIL a: x (try 3)")
        self.assertEqual(run.call_count, 3)
        self.assertTrue((self.args.grid / "a.native.try2.log").exists())


class CaseResultTest(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.out = Path(temp.name)
        (self.out / "native").mkdir()
        (self.out / "native" / "report.ini").write_text(
            "[lockstep]\nframes = 9\ndifferent_frames = 2\n"
        )
        self.logs = {side: self.out / f"{side}.log" for side in MODULE.SIDES}

    def result(self) -> str:
        # The harness exits 1 when a row or a pair differs.
        statuses = {side: 1 for side in MODULE.SIDES}
        return MODULE.case_result("a", self.out, statuses, self.logs, 3.0)

    def test_counts_the_frames_of_a_run_that_kept_the_case(self) -> None:
        (self.out / "retail").mkdir()
        (self.out / "retail" / "report.ini").write_text("[report]\nrows = 9\n")

        self.assertEqual(self.result(), "a: 9 frames, 2 differ, 3 fps")

    def test_counts_the_frames_without_a_retail_report(self) -> None:
        self.assertEqual(self.result(), "a: 9 frames, 2 differ, 3 fps")

    def test_fails_a_case_that_the_original_left(self) -> None:
        (self.out / "retail").mkdir()
        (self.out / "retail" / "report.ini").write_text(
            "[difference]\nrow = 14732\nframe = 14732\n"
            "effect_rng_seed = expected 1, actual 2\n"
        )

        self.assertEqual(
            self.result(),
            "FAIL a: the original left the case at row 14732"
            " (effect_rng_seed expected 1, actual 2)",
        )


class KillTreeTest(unittest.TestCase):
    def test_kills_the_programs_a_run_started_on_windows(self) -> None:
        process = mock.Mock(pid=42)
        process.wait.return_value = 1
        with (
            mock.patch.object(MODULE.sys, "platform", "win32"),
            mock.patch.object(MODULE.subprocess, "run") as run,
        ):
            status = MODULE.kill_tree(process)

        self.assertEqual(status, 1)
        self.assertEqual(run.call_args.args[0], ["taskkill", "/F", "/T", "/PID", "42"])
        process.kill.assert_called_once_with()

    def test_kills_only_the_process_elsewhere(self) -> None:
        process = mock.Mock(pid=42)
        with (
            mock.patch.object(MODULE.sys, "platform", "linux"),
            mock.patch.object(MODULE.subprocess, "run") as run,
        ):
            MODULE.kill_tree(process)

        run.assert_not_called()
        process.kill.assert_called_once_with()


class MoveAsideTest(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name) / "a.log"
        self.path.write_text("log")
        self.target = Path(temp.name) / "a.try1.log"

    def test_waits_for_a_held_file(self) -> None:
        replace = Path.replace
        calls = []

        def held_once(path: Path, target: Path) -> Path:
            calls.append(path)
            if len(calls) == 1:
                raise PermissionError("held")
            return replace(path, target)

        with (
            mock.patch.object(Path, "replace", held_once),
            mock.patch.object(MODULE.time, "sleep"),
        ):
            MODULE.move_aside(self.path, self.target)

        self.assertEqual(len(calls), 2)
        self.assertFalse(self.path.exists())
        self.assertEqual(self.target.read_text(), "log")

    def test_copies_a_file_held_past_the_wait(self) -> None:
        with mock.patch.object(Path, "replace", side_effect=PermissionError("held")):
            MODULE.move_aside(self.path, self.target, wait=0)

        self.assertEqual(self.target.read_text(), "log")


if __name__ == "__main__":
    unittest.main()
