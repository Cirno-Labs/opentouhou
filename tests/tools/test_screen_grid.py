"""Tests of tools/screen_grid on grids of tiny generated images."""

import importlib.machinery
import importlib.util
import json
import re
import struct
import tempfile
import unittest
import zipfile
import zlib
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from unittest import mock

TOOL = Path(__file__).resolve().parents[2] / "tools" / "screen_grid" / "screen_grid"

LOADER = importlib.machinery.SourceFileLoader("screen_grid", str(TOOL))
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


class ScreenGridTest(unittest.TestCase):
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

    def test_ranges_join_runs_of_one_step(self) -> None:
        self.assertEqual(MODULE.ranges([1, 2, 3, 10, 20, 30, 35]), "1-3, 10-30, 35")
        self.assertEqual(MODULE.ranges([7]), "7")

    def test_diff_folds_pairs_of_the_same_images(self) -> None:
        self.add_pair("a", 0, (0, 0, 0), (0, 0, 0))
        self.add_pair("a", 1, (0, 0, 0), (9, 0, 0))
        self.add_pair("a", 2, (0, 0, 0), (9, 0, 0))
        self.add_pair("b", 5, (0, 0, 0), (9, 0, 0))
        self.add_pair("b", 6, (0, 0, 0), (0, 40, 0))
        self.write_tsv("a", ["0\t0\t0\n", "1\t4\t9\n", "2\t4\t9\n", "3\t-1\t0\n"])
        self.write_tsv("b", ["5\t4\t9\n", "6\t4\t40\n"])
        status, out = main("diff", self.grid)
        self.assertEqual(status, 0)
        self.assertIn("2 cases, 0 the same; 4 pairs differ, 2 distinct", out)
        summary = json.loads((self.grid / "pairs.json").read_text())
        self.assertEqual(
            summary["cases"]["a"], {"frames": 4, "differ": 2, "missing": 1}
        )
        folded = {p["f"]: p for p in summary["pairs"]}
        self.assertEqual(sorted(folded), [1, 6])
        self.assertEqual(folded[1]["n"], 3)
        self.assertEqual(folded[1]["at"], [["a", "1-2"], ["b", "5"]])
        self.assertEqual(folded[6]["n"], 1)

    def test_diff_names_cases_without_a_comparison(self) -> None:
        self.add_pair("a", 1, (0, 0, 0), (9, 0, 0))
        self.write_tsv("a", ["1\t4\t9\n"])
        (self.grid / "b" / "native" / "shots").mkdir(parents=True)
        status, out = main("diff", self.grid)
        self.assertEqual(status, 0)
        self.assertIn("not compared: b", out)

    def test_diff_fails_on_a_grid_without_comparisons(self) -> None:
        self.grid.mkdir()
        with redirect_stdout(StringIO()), mock.patch("sys.stderr", StringIO()):
            self.assertEqual(MODULE.main(["diff", str(self.grid)]), 1)

    def test_browse_writes_the_pairs_and_the_grids_path(self) -> None:
        self.add_pair("a", 1, (0, 0, 0), (9, 0, 0))
        self.write_tsv("a", ["1\t4\t9\n"])
        summary = self.dir / "out" / "pairs.json"
        summary.parent.mkdir()
        main("diff", self.grid, "--out", summary)
        page = self.dir / "out" / "index.html"
        status, _ = main(
            "browse", self.grid, "--summary", summary, "--out", page, "--title", "a<b"
        )
        self.assertEqual(status, 0)
        text = page.read_text()
        self.assertIn("<title>a&lt;b</title>", text)
        self.assertIn('const BASE = "../grid/";', text)
        pairs = json.loads(re.search(r"const PAIRS = (.*);\n", text).group(1))
        self.assertEqual([(p["c"], p["f"]) for p in pairs], [("a", 1)])
        self.assertNotIn("__", text)

    def test_browse_inside_the_grid_uses_relative_paths(self) -> None:
        self.add_pair("a", 1, (0, 0, 0), (9, 0, 0))
        self.write_tsv("a", ["1\t4\t9\n"])
        main("diff", self.grid)
        status, _ = main("browse", self.grid)
        self.assertEqual(status, 0)
        self.assertIn('const BASE = "";', (self.grid / "index.html").read_text())

    def test_lockstep_runs_both_sides_in_parallel(self) -> None:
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
                "lockstep",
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

    def test_lockstep_reports_a_failed_side(self) -> None:
        case = self.make_case("x", 10)

        def popen(command, **kwargs):
            proc = mock.Mock()
            proc.wait.return_value = 2 if "--backend" in command else 0
            return proc

        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "lockstep",
                self.grid,
                case,
                "--backend",
                "dosbox",
                "--data",
                self.dir,
            )
        self.assertEqual(status, 1)
        self.assertIn("FAIL x: retail exit status 2", out)

    def test_lockstep_fails_when_no_frames_compared(self) -> None:
        case = self.make_case("empty", 10)

        def popen(command, **kwargs):
            proc = mock.Mock()
            proc.wait.return_value = 1
            return proc

        with mock.patch.object(MODULE.subprocess, "Popen", popen):
            status, out = main(
                "lockstep",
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

    def test_lockstep_fails_when_report_has_zero_frames(self) -> None:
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
                "lockstep",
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


if __name__ == "__main__":
    unittest.main()
