"""Tests of tools/harness without a game."""

import contextlib
import hashlib
import importlib.machinery
import importlib.util
import io
import json
import os
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path
from types import ModuleType
from unittest import mock

TOOLS_DIR = Path(__file__).resolve().parents[2] / "tools"


def load(name: str) -> ModuleType:
    loader = importlib.machinery.SourceFileLoader(name, str(TOOLS_DIR / name))
    spec = importlib.util.spec_from_loader(name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


harness = load("harness")


def write_capture(
    command: list[str], env: dict[str, str] | None = None
) -> subprocess.CompletedProcess[str]:
    Path(command[2]).write_bytes(b"captured case")
    return subprocess.CompletedProcess(command, 0)


class HarnessTest(unittest.TestCase):
    def setUp(self) -> None:
        # resolve: on macOS the temporary folder lies behind a symlink.
        self.dir = Path(tempfile.mkdtemp()).resolve()

    def test_a_capture_passes_the_command_line_to_the_program(self) -> None:
        commands = []

        def run(
            command: list[str], env: dict[str, str] | None = None
        ) -> subprocess.CompletedProcess[str]:
            commands.append(command)
            return write_capture(command, env)

        script = self.dir / "inputs.txt"
        script.write_text("frames 1\n")
        rpy = self.dir / "x.rpy"
        program = self.dir / "th06native"
        program.touch()
        argv = ["capture", "th06", str(self.dir / "c.othtc"), "--data"]
        argv += [str(self.dir), "--script", str(script), "--headless"]
        argv += ["--file", f"{rpy}=replay/a.rpy", "--program", str(program)]
        with mock.patch.object(harness.subprocess, "run", run):
            self.assertEqual(harness.main(argv), 0)
        command = commands[0]
        self.assertEqual(command[0], str(program))
        self.assertEqual(command[1], "capture")
        self.assertEqual(Path(command[2]).name, "c.othtc")
        self.assertEqual(Path(command[2]).parent.parent, self.dir)
        self.assertIn("--headless", command)
        self.assertEqual(command[command.index("--script") + 1], str(script))
        self.assertEqual(command[command.index("--file") + 1], f"{rpy}=replay/a.rpy")

    def test_a_capture_keeps_selected_screenshots_in_its_output(self) -> None:
        program = self.dir / "th04native"
        program.touch()
        script = self.dir / "inputs.txt"
        script.write_text("frames 1\n")
        shots = self.dir / "frames.txt"
        shots.write_text("0\n")
        out = self.dir / "screenshots"
        argv = ["capture", "th04", str(self.dir / "c.othtc")]
        argv += ["--data", str(self.dir), "--script", str(script)]
        argv += ["--out", str(out), "--shots", "@" + str(shots)]
        argv += ["--fast"]
        argv += ["--program", str(program)]
        with mock.patch.object(harness.subprocess, "run") as run:
            run.side_effect = write_capture
            self.assertEqual(harness.main(argv), 0)
        command = run.call_args.args[0]
        self.assertEqual(command[command.index("--out") + 1], str(out))
        self.assertEqual(command[command.index("--shots") + 1], "@" + str(shots))
        self.assertIn("--fast", command)

    def test_capture_screenshots_require_a_persistent_output(self) -> None:
        argv = ["capture", "th04", str(self.dir / "c.othtc")]
        argv += ["--data", str(self.dir), "--shots", "0"]
        with self.assertRaises(SystemExit):
            harness.main(argv)

    def test_capture_replaces_its_destination_only_after_success(self) -> None:
        program = self.dir / "th06native"
        program.touch()
        case = self.dir / "c.othtc"
        argv = ["capture", "th06", str(case), "--data", str(self.dir)]
        argv += ["--program", str(program)]
        for status, content in [(0, None), (0, b""), (1, b"partial")]:
            with self.subTest(status=status, content=content):
                case.write_bytes(b"old case")

                def run(
                    command: list[str],
                    env: dict[str, str] | None = None,
                    *,
                    content: bytes | None = content,
                    status: int = status,
                ) -> subprocess.CompletedProcess[str]:
                    if content is not None:
                        Path(command[2]).write_bytes(content)
                    return subprocess.CompletedProcess(command, status)

                with (
                    mock.patch.object(harness.subprocess, "run", run),
                    mock.patch("sys.stderr", new_callable=io.StringIO),
                ):
                    self.assertEqual(harness.main(argv), status or 2)
                self.assertEqual(case.read_bytes(), b"old case")
                self.assertEqual(list(self.dir.glob(".harness-capture-*")), [])
        with mock.patch.object(harness.subprocess, "run", write_capture):
            self.assertEqual(harness.main(argv), 0)
        self.assertEqual(case.read_bytes(), b"captured case")

    def test_capture_requires_a_new_case_file(self) -> None:
        program = self.dir / "th06native"
        program.touch()
        case = self.dir / "c.othtc"
        argv = ["capture", "th06", str(case), "--data", str(self.dir)]
        argv += ["--program", str(program)]
        with (
            mock.patch.object(harness.subprocess, "run") as run,
            mock.patch("sys.stderr", new_callable=io.StringIO) as stderr,
        ):
            run.return_value.returncode = 0
            self.assertEqual(harness.main(argv), 2)
        self.assertIn("capture produced no case", stderr.getvalue())
        self.assertFalse(case.exists())

    def test_batch_keeps_the_log_when_no_case_was_written(self) -> None:
        sources = self.dir / "sources"
        sources.mkdir()
        (sources / "menu.txt").write_text("frames 1\n")
        out = self.dir / "captured"
        argv = ["capture-batch", "th06", str(sources), str(out)]
        argv += ["--data", str(self.dir), "--jobs", "1"]
        with (
            mock.patch.object(harness.subprocess, "run") as run,
            mock.patch("sys.stdout", new_callable=io.StringIO) as stdout,
        ):
            run.return_value.returncode = 0
            self.assertEqual(harness.main(argv), 1)
        self.assertIn("FAIL menu", stdout.getvalue())
        self.assertTrue((out / "menu.log").is_file())

    def test_a_dosbox_run_starts_a_container_with_its_paths(self) -> None:
        commands = []

        def run(command, env=None):
            commands.append(command)
            return mock.Mock(returncode=0)

        case = self.dir / "cases" / "c.othtc"
        case.parent.mkdir()
        case.touch()
        data = self.dir / "data"
        data.mkdir()
        out = self.dir / "out"
        program = self.dir / "bin" / "th01dosbox"
        program.parent.mkdir()
        program.touch()
        argv = ["replay", str(case), "--backend", "dosbox", "--data", str(data)]
        argv += ["--out", str(out), "--program", str(program)]
        with (
            mock.patch.object(harness.subprocess, "run", run),
            mock.patch.object(harness, "read_manifest") as manifest,
            mock.patch.object(harness.shutil, "which", return_value=None),
        ):
            manifest.return_value = {"case": {"game": "th01"}}
            self.assertEqual(harness.main(argv), 0)
        command = commands[0]
        self.assertEqual(command[:4], ["docker", "run", "--rm", "--init"])
        self.assertIn(f"{data}:{data}:ro", command)
        self.assertIn(f"{out}:{out}", command)
        self.assertIn(f"{case.parent}:{case.parent}:ro", command)
        self.assertIn(f"{program.parent}:{program.parent}:ro", command)
        image = command.index(harness.dosbox_image())
        self.assertEqual(command[image + 1 : image + 3], [str(program), "replay"])
        self.assertTrue(out.is_dir())

    def test_dosbox_live_mounts_only_its_display_socket(self) -> None:
        self.check_live_display_socket(Path("/tmp/.X11-unix/X364"))

    def test_dosbox_live_accepts_a_private_display_socket(self) -> None:
        self.check_live_display_socket(self.dir / "X364")

    def check_live_display_socket(self, source: Path) -> None:
        program = self.dir / "th01dosbox"
        program.touch()
        out = self.dir / "out"
        argv = ["capture", "th01", str(self.dir / "c.othtc"), "--data"]
        argv += [str(self.dir), "--live", "--backend", "dosbox"]
        argv += ["--program", str(program), "--out", str(out)]
        with (
            mock.patch.dict(
                harness.os.environ,
                {
                    "DISPLAY": ":364",
                    "XAUTHORITY": "",
                    "OPENTOUHOU_X11_SOCKET": str(source),
                },
            ),
            mock.patch.object(harness.shutil, "which", return_value=None),
            mock.patch.object(Path, "is_socket", return_value=True),
            mock.patch.object(harness.subprocess, "run") as run,
        ):

            def capture(
                command: list[str], env: dict[str, str] | None = None
            ) -> subprocess.CompletedProcess[str]:
                index = command.index(str(program))
                return write_capture(command[index:], env)

            run.side_effect = capture
            self.assertEqual(harness.main(argv), 0)
        command = run.call_args.args[0]
        self.assertIn("--live", command)
        self.assertIn("DISPLAY=:364", command)
        self.assertIn("SDL_VIDEODRIVER=x11", command)
        self.assertIn(f"{source.resolve()}:/tmp/.X11-unix/X364:ro", command)
        self.assertNotIn("/tmp/.X11-unix:/tmp/.X11-unix", command)

    def test_dosbox_live_needs_a_local_display(self) -> None:
        program = self.dir / "th01dosbox"
        program.touch()
        argv = ["capture", "th01", str(self.dir / "c.othtc"), "--data", str(self.dir)]
        argv += ["--live", "--backend", "dosbox", "--program", str(program)]
        with (
            mock.patch.dict(harness.os.environ, {"DISPLAY": "remote:0"}),
            mock.patch.object(harness.shutil, "which", return_value=None),
            mock.patch.object(harness.subprocess, "run") as run,
        ):
            self.assertEqual(harness.main(argv), 2)
        run.assert_not_called()

    def test_window_needs_the_retail_backend(self) -> None:
        argv = ["capture", "th06", str(self.dir / "c.othtc"), "--data"]
        argv += [str(self.dir), "--live", "--window"]
        with self.assertRaises(SystemExit):
            harness.main(argv)

    def write_patch(
        self, patch_id: str, dependencies: list[str], root: str = "patches"
    ) -> None:
        patch = self.dir / root / patch_id
        patch.mkdir(parents=True)
        (patch / "patch.js").write_text(json.dumps({"dependencies": dependencies}))

    def test_mods_load_after_their_dependencies(self) -> None:
        self.write_patch("thpatch/lang_en", ["base_tsa", "nmlgc/script_latin"])
        self.write_patch("nmlgc/base_tsa", [])
        self.write_patch("nmlgc/script_latin", ["base_tsa"])
        self.write_patch("a/base_tsa", [])
        self.write_patch("a/lang_de", [])
        patches = [self.dir / "patches"]
        installed = harness.installed_patches(patches)
        self.assertEqual(harness.resolve_patch(installed, "lang_en"), "thpatch/lang_en")
        self.assertEqual(harness.resolve_patch(installed, "base_tsa"), "a/base_tsa")
        self.assertEqual(
            harness.load_order(patches, "thpatch/lang_en"),
            ["a/base_tsa", "nmlgc/base_tsa", "nmlgc/script_latin", "thpatch/lang_en"],
        )
        with self.assertRaises(SystemExit):
            harness.resolve_patch(installed, "lang_fr")

    def test_patches_come_from_the_first_folder_that_has_them(self) -> None:
        self.write_patch("opentouhou/fix", ["nmlgc/base_tsa"], root="cases")
        self.write_patch("nmlgc/base_tsa", [], root="cases")
        (self.dir / "cases/nmlgc/base_tsa/extra.js").write_text("{}")
        self.write_patch("nmlgc/base_tsa", [])
        self.write_patch("thpatch/lang_en", ["nmlgc/base_tsa"])
        roots = harness.patch_roots(
            os.pathsep.join([str(self.dir / "patches"), "", str(self.dir / "cases")])
        )
        self.assertEqual(roots, [self.dir / "patches", self.dir / "cases"])
        dirs = harness.patch_dirs(roots)
        self.assertEqual(dirs["nmlgc/base_tsa"], self.dir / "patches/nmlgc/base_tsa")
        self.assertEqual(dirs["opentouhou/fix"], self.dir / "cases/opentouhou/fix")
        self.assertEqual(
            harness.load_order(roots, "opentouhou/fix,thpatch/lang_en"),
            ["nmlgc/base_tsa", "opentouhou/fix", "thpatch/lang_en"],
        )
        self.assertEqual(harness.merged_patches(tuple(roots[:1])), roots[0])
        merged = harness.merged_patches(tuple(roots))
        self.assertEqual(harness.installed_patches([merged]), sorted(dirs))
        for patch_id, patch_dir in dirs.items():
            self.assertEqual((merged / patch_id).resolve(), patch_dir.resolve())
        self.assertFalse((merged / "nmlgc/base_tsa/extra.js").exists())
        self.assertIs(harness.merged_patches(tuple(roots)), merged)
        with mock.patch.object(Path, "symlink_to", side_effect=OSError):
            copied = harness.merged_patches.__wrapped__(tuple(roots))
        self.assertEqual(harness.installed_patches([copied]), sorted(dirs))
        self.assertFalse((copied / "nmlgc/base_tsa").is_symlink())
        self.assertFalse((copied / "nmlgc/base_tsa/extra.js").exists())

    def write_cases(self, mods: str) -> Path:
        """Writes a cases folder with patches/, a case with mods and the
        pin of the thpatch folder patches/ beside it; returns the case."""
        self.write_patch("thpatch/lang_en", ["nmlgc/base_tsa"])
        self.write_patch("nmlgc/base_tsa", [])
        self.write_patch("opentouhou/fix", [], root="cases/patches")
        case = self.dir / "cases/th06/c.othtc"
        case.parent.mkdir(parents=True)
        with zipfile.ZipFile(case, "w") as archive:
            archive.writestr(
                "case.ini", f"[case]\ngame = th06\n[backend]\nmods = {mods}\n"
            )
        argv = ["thpatch-mirror", str(self.dir / "cases"), "--commit", "3de0589"]
        argv += ["--pin-root", str(self.dir / "patches"), "--patches"]
        argv += [
            os.pathsep.join(
                [str(self.dir / "cases/patches"), str(self.dir / "patches")]
            )
        ]
        self.assertEqual(harness.main(argv), 0)
        return case

    def test_a_patch_hash_covers_each_file_and_its_path(self) -> None:
        self.write_patch("thpatch/lang_en", [])
        patch = self.dir / "patches/thpatch/lang_en"
        (patch / "th06").mkdir()
        (patch / "th06/msg.js").write_text("{}")
        lines = sorted(
            f"{name}\t{hashlib.sha256((patch / name).read_bytes()).hexdigest()}\n"
            for name in ("patch.js", "th06/msg.js")
        )
        expected = hashlib.sha256("".join(lines).encode()).hexdigest()
        self.assertEqual(harness.patch_hash.__wrapped__(patch), expected)
        (patch / "th06/msg.js").rename(patch / "th06/msg2.js")
        self.assertNotEqual(harness.patch_hash.__wrapped__(patch), expected)

    def test_the_pin_sits_beside_the_cases_patches_folder(self) -> None:
        case = self.write_cases("thpatch/lang_en")
        mirror = self.dir / "cases" / harness.MIRROR_FILE
        self.assertEqual(harness.find_mirror(case), mirror)
        (self.dir / "patches").rename(self.dir / "thpatch")
        self.assertIsNone(harness.find_mirror(self.dir / "c.othtc"))
        roots = [str(self.dir / "cases/patches"), str(self.dir / "thpatch")]
        argv = ["check-patches", str(case), "--patches", os.pathsep.join(roots)]
        mirror.unlink()
        with self.assertRaises(SystemExit) as raised:
            harness.main(argv)
        self.assertIn("is missing", str(raised.exception))

    def test_the_pin_lists_the_thpatch_patches_that_the_cases_load(self) -> None:
        self.write_cases("opentouhou/fix,thpatch/lang_en")
        mirror = harness.read_mirror(self.dir / "cases" / harness.MIRROR_FILE)
        self.assertEqual(mirror.commit, "3de0589")
        self.assertEqual(sorted(mirror.hashes), ["nmlgc/base_tsa", "thpatch/lang_en"])

    def test_a_case_with_mods_checks_its_patches_against_the_pin(self) -> None:
        case = self.write_cases("opentouhou/fix,thpatch/lang_en")
        roots = os.pathsep.join(
            [str(self.dir / "cases/patches"), str(self.dir / "patches")]
        )
        argv = ["check-patches", str(case), "--patches", roots]
        self.assertEqual(harness.main(argv), 0)
        (self.dir / "cases/patches/opentouhou/fix/new.js").write_text("{}")
        harness.patch_hash.cache_clear()
        self.assertEqual(harness.main(argv), 0)
        (self.dir / "patches/nmlgc/base_tsa/patch.js").write_text("{} ")
        harness.patch_hash.cache_clear()
        with self.assertRaises(SystemExit) as raised:
            harness.main(argv)
        self.assertIn("3de0589", str(raised.exception))
        self.assertIn("nmlgc/base_tsa differs", str(raised.exception))
        outside = self.dir / "c.othtc"
        case.rename(outside)
        (self.dir / "patches").rename(self.dir / "thpatch")
        roots = os.pathsep.join(
            [str(self.dir / "cases/patches"), str(self.dir / "thpatch")]
        )
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.assertEqual(
                harness.main(["check-patches", str(outside), "--patches", roots]), 0
            )
        self.assertIn("not checked", log.getvalue())

    def test_a_retail_replay_with_mods_gets_a_thcrap_configuration(self) -> None:
        self.write_patch("thpatch/lang_en", ["nmlgc/base_tsa"])
        self.write_patch("nmlgc/base_tsa", [])
        # The case sits beside patches/, as among the cases, with no pins.
        (self.dir / harness.MIRROR_FILE).write_text("commit 3de0589\n")
        commands = []

        def run(command, env=None):
            commands.append(command)
            return mock.Mock(returncode=0)

        program = self.dir / "th06retail.exe"
        program.write_bytes(b"")
        out = self.dir / "out"
        manifest = {"case": {"game": "th06"}, "backend": {"mods": "thpatch/lang_en"}}
        argv = ["replay", str(self.dir / "c.othtc"), "--data", str(self.dir)]
        argv += ["--out", str(out), "--backend", "retail", "--program", str(program)]
        argv += ["--patches", str(self.dir / "patches"), "--thcrap", str(self.dir)]
        with (
            mock.patch.object(harness, "read_manifest", return_value=manifest),
            mock.patch.object(harness, "under_wine", return_value=False),
            mock.patch.object(harness.subprocess, "run", run),
        ):
            self.assertEqual(harness.main(argv), 0)
        config = json.loads((out / "thcrap.js").read_text())
        archives = [patch["archive"] for patch in config["patches"]]
        self.assertTrue(archives[0].endswith("base_tsa\\"))
        self.assertTrue(archives[1].endswith("lang_en\\"))
        self.assertIn("--thcrap-config", commands[0])

    def test_a_replay_passes_its_draw_dump_frame_to_the_program(self) -> None:
        commands = []

        def run(command, env=None):
            commands.append(command)
            return mock.Mock(returncode=0)

        program = self.dir / "th06.exe"
        program.write_bytes(b"")
        manifest = {"case": {"game": "th06"}}
        argv = ["replay", str(self.dir / "c.othtc"), "--data", str(self.dir)]
        argv += ["--out", str(self.dir / "out"), "--program", str(program)]
        argv += ["--dump-draws", "1616"]
        with (
            mock.patch.object(harness, "read_manifest", return_value=manifest),
            mock.patch.object(harness, "under_wine", return_value=False),
            mock.patch.object(harness.subprocess, "run", run),
        ):
            self.assertEqual(harness.main(argv), 0)
        command = commands[0]
        index = command.index("--dump-draws")
        self.assertEqual(command[index + 1], "1616")

    def test_cycles_pass_from_the_case_or_script_to_the_program(self) -> None:
        commands = []

        def run(command, env=None):
            commands.append(command)
            return mock.Mock(returncode=0)

        program = self.dir / "th02dosbox"
        program.touch()
        manifest = {"case": {"game": "th02"}, "backend": {"cycles": "1000000"}}
        argv = ["replay", str(self.dir / "c.othtc"), "--data", str(self.dir)]
        argv += ["--out", str(self.dir / "out"), "--program", str(program)]
        with (
            mock.patch.object(harness, "read_manifest", return_value=manifest),
            mock.patch.object(harness.subprocess, "run", run),
        ):
            self.assertEqual(harness.main(argv), 0)
        index = commands[0].index("--cycles")
        self.assertEqual(commands[0][index + 1], "1000000")
        script = self.dir / "s.txt"
        script.write_text("frames 9\nbackend cycles 2000  # fast\n")
        self.assertEqual(harness.script_backend(script, "cycles"), "2000")
        self.assertIsNone(harness.script_backend(script, "mods"))

    def test_a_check_replays_each_case_on_its_backend(self) -> None:
        program = self.dir / "th04dosbox"
        program.touch()
        cases = self.dir / "cases"
        cases.mkdir()
        (cases / "a.othtc").touch()
        argv = ["check", "th04", str(cases), "--data", str(self.dir)]
        argv += ["--backend", "dosbox", "--program", str(program)]
        with mock.patch.object(harness.subprocess, "run") as run:
            run.return_value.returncode = 0
            run.return_value.stdout = ""
            harness.main(argv)
        command = run.call_args.args[0]
        self.assertEqual(command[2], "replay")
        self.assertEqual(command[command.index("--backend") + 1], "dosbox")

    def test_a_drawing_check_prints_what_view_pairing_could_not_do(self) -> None:
        program = self.dir / "th06native"
        program.touch()
        cases = self.dir / "cases"
        cases.mkdir()
        (cases / "a.othtc").touch()
        (cases / "b.othtc").touch()
        argv = ["check", "th06", str(cases), "--data", str(self.dir), "--draw"]
        argv += ["--program", str(program)]
        steps = iter(("1.5", "4"))

        def run(command: list[str], **kwargs: object) -> mock.Mock:
            self.assertNotIn("--headless", command)
            out = Path(command[command.index("--out") + 1])
            report = "rows = 3\nunpaired_views = 1\nlargest_camera_step = "
            worlds = "paired_worlds = 10\nzero_scale_worlds = 1\n"
            worlds += "sheared_worlds = 2\nflipped_worlds = 3\n"
            (out / "report.ini").write_text(report + next(steps) + "\n" + worlds)
            return mock.Mock(returncode=0, stdout="")

        output = io.StringIO()
        with (
            mock.patch.object(harness.subprocess, "run", side_effect=run),
            contextlib.redirect_stdout(output),
        ):
            harness.main([*argv, "--jobs", "1"])
        lines = output.getvalue().splitlines()
        self.assertIn("unpaired_views = 1  largest_camera_step = 1.5", lines[0])
        self.assertEqual(
            lines[-1],
            "2 cases, 0 failed, 2 unpaired views, largest camera step 4,"
            " 20 paired worlds (2 zero scale, 4 sheared, 6 flipped)",
        )

    def test_capture_rpy_stages_into_the_games_slot(self) -> None:
        program = self.dir / "th06native"
        program.touch()
        rpy = self.dir / "x.rpy"
        rpy.touch()
        argv = [
            "capture",
            "th06",
            str(self.dir / "c.othtc"),
            "--data",
            str(self.dir),
            "--rpy",
            str(rpy),
            "--headless",
            "--program",
            str(program),
        ]
        with mock.patch.object(harness.subprocess, "run") as run:
            run.side_effect = write_capture
            self.assertEqual(harness.main(argv), 0)
        command = run.call_args.args[0]
        self.assertEqual(command[1], "capture")
        self.assertEqual(Path(command[2]).name, "c.othtc")
        self.assertIn(f"{rpy}=replay/th6_01.rpy", command)
        self.assertIn("--headless", command)


if __name__ == "__main__":
    unittest.main()
