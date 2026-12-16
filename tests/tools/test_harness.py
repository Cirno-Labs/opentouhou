"""Tests of tools/harness without a game."""

import importlib.machinery
import importlib.util
import json
import tempfile
import unittest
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


class HarnessTest(unittest.TestCase):
    def setUp(self) -> None:
        # resolve: on macOS the temporary folder lies behind a symlink.
        self.dir = Path(tempfile.mkdtemp()).resolve()

    def test_a_capture_passes_the_command_line_to_the_program(self) -> None:
        commands = []

        def run(command, env=None):
            commands.append(command)
            return mock.Mock(returncode=0)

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
        self.assertEqual(command[1:3], ["capture", str(self.dir / "c.othtc")])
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
        argv += ["--program", str(program)]
        with mock.patch.object(harness.subprocess, "run") as run:
            run.return_value.returncode = 0
            self.assertEqual(harness.main(argv), 0)
        command = run.call_args.args[0]
        self.assertEqual(command[command.index("--out") + 1], str(out))
        self.assertEqual(command[command.index("--shots") + 1], "@" + str(shots))

    def test_capture_screenshots_require_a_persistent_output(self) -> None:
        argv = ["capture", "th04", str(self.dir / "c.othtc")]
        argv += ["--data", str(self.dir), "--shots", "0"]
        with self.assertRaises(SystemExit):
            harness.main(argv)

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
        image = command.index(harness.DOSBOX_IMAGE)
        self.assertEqual(command[image + 1 : image + 3], [str(program), "replay"])
        self.assertTrue(out.is_dir())

    def test_dosbox_takes_no_live_capture(self) -> None:
        argv = ["capture", "th01", str(self.dir / "c.othtc"), "--data"]
        argv += [str(self.dir), "--live", "--backend", "dosbox"]
        with self.assertRaises(SystemExit):
            harness.main(argv)

    def test_window_needs_the_retail_backend(self) -> None:
        argv = ["capture", "th06", str(self.dir / "c.othtc"), "--data"]
        argv += [str(self.dir), "--live", "--window"]
        with self.assertRaises(SystemExit):
            harness.main(argv)

    def write_patch(self, patch_id: str, dependencies: list[str]) -> None:
        patch = self.dir / "patches" / patch_id
        patch.mkdir(parents=True)
        (patch / "patch.js").write_text(json.dumps({"dependencies": dependencies}))

    def test_mods_load_after_their_dependencies(self) -> None:
        self.write_patch("thpatch/lang_en", ["base_tsa", "nmlgc/script_latin"])
        self.write_patch("nmlgc/base_tsa", [])
        self.write_patch("nmlgc/script_latin", ["base_tsa"])
        self.write_patch("a/base_tsa", [])
        self.write_patch("a/lang_de", [])
        patches = self.dir / "patches"
        installed = harness.installed_patches(patches)
        self.assertEqual(harness.resolve_patch(installed, "lang_en"), "thpatch/lang_en")
        self.assertEqual(harness.resolve_patch(installed, "base_tsa"), "a/base_tsa")
        self.assertEqual(
            harness.load_order(patches, "thpatch/lang_en"),
            ["a/base_tsa", "nmlgc/base_tsa", "nmlgc/script_latin", "thpatch/lang_en"],
        )
        with self.assertRaises(SystemExit):
            harness.resolve_patch(installed, "lang_fr")

    def test_a_retail_replay_with_mods_gets_a_thcrap_configuration(self) -> None:
        self.write_patch("thpatch/lang_en", ["nmlgc/base_tsa"])
        self.write_patch("nmlgc/base_tsa", [])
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
            run.return_value.returncode = 0
            self.assertEqual(harness.main(argv), 0)
        command = run.call_args.args[0]
        self.assertEqual(command[1:3], ["capture", str(self.dir / "c.othtc")])
        self.assertIn(f"{rpy}=replay/th6_01.rpy", command)
        self.assertIn("--headless", command)


if __name__ == "__main__":
    unittest.main()
