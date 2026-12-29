"""Tests of tools/harness recapture, the input script that it rebuilds from a
case, and of attach and audio."""

import importlib.machinery
import importlib.util
import io
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path
from types import ModuleType
from unittest import mock

TOOLS_DIR = Path(__file__).resolve().parents[2] / "tools"


def load_tool(path: Path) -> ModuleType:
    """Load a tool, a script without .py, as a module."""
    loader = importlib.machinery.SourceFileLoader(path.name, str(path))
    module = importlib.util.module_from_spec(
        importlib.util.spec_from_loader(loader.name, loader)
    )
    loader.exec_module(module)
    return module


HARNESS = load_tool(TOOLS_DIR / "harness")

CASE_INI = """[case]
frames = 120

[start]
difficulty = 1
"""

INPUTS = """# Stage 1 on Normal, with a bomb.
#
# Checks the bomb's damage.

frames 120
clock 0 16
60 shot
90 bomb
"""


class RecaptureTest(unittest.TestCase):
    def setUp(self) -> None:
        self.dir = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()
        self.source = self.dir / "source.othtc"
        with zipfile.ZipFile(self.source, "w") as case:
            case.writestr("case.ini", CASE_INI)
            case.writestr("inputs.txt", INPUTS)

    def script(self) -> list[str]:
        """Run recapture with the capture replaced, and return the lines of
        the script that it passes."""
        scripts = []

        def capture(
            command: list[str], env: dict[str, str] | None = None
        ) -> subprocess.CompletedProcess[str]:
            path = Path(command[command.index("--script") + 1])
            scripts.append(path.read_text())
            Path(command[2]).write_bytes(b"captured case")
            return subprocess.CompletedProcess(command, 0)

        program = self.dir / "th06native"
        program.touch()
        args = [
            "recapture",
            "th06",
            str(self.source),
            str(self.dir / "new.othtc"),
            "--data",
            str(self.dir),
            "--program",
            str(program),
        ]
        with mock.patch.object(HARNESS.subprocess, "run", capture):
            self.assertEqual(HARNESS.main(args), 0)
        return scripts[0].splitlines()

    def test_keeps_the_description_first(self) -> None:
        lines = self.script()
        description = INPUTS.splitlines()[:4]
        self.assertEqual(description[3], "")
        self.assertEqual(lines[:4], description)
        self.assertEqual(lines[4], "frames 120")

    def test_rebuilds_the_rest(self) -> None:
        lines = self.script()
        self.assertIn("start difficulty 1", lines)
        self.assertIn("90 bomb", lines)
        self.assertFalse(any(line.startswith("clock ") for line in lines))

    def test_dosbox_mounts_the_rebuilt_script_and_staged_files(self) -> None:
        with zipfile.ZipFile(self.source, "w") as case:
            case.writestr(
                "case.ini",
                CASE_INI + "\n[preconditions]\n"
                "1 = stage files/config.ini -> config.ini\n",
            )
            case.writestr("files/config.ini", "[game]\nrank=easy\n")
            case.writestr("inputs.txt", INPUTS)
        data = self.dir / "original"
        data.mkdir()
        image = data / "game.hdi"
        image.touch()
        program = self.dir / "bin" / "th03dosbox"
        program.parent.mkdir()
        program.touch()
        destination = self.dir / "cases" / "new.othtc"
        output = self.dir / "screenshots"

        def capture(
            command: list[str], env: dict[str, str] | None = None
        ) -> subprocess.CompletedProcess[str]:
            self.assertEqual(command[:4], ["docker", "run", "--rm", "--init"])
            self.assertIn(f"{data}:{data}:ro", command)
            self.assertIn(f"{destination.parent}:{destination.parent}", command)
            self.assertIn(f"{output}:{output}", command)
            script = Path(command[command.index("--script") + 1])
            self.assertIn(f"{script.parent}:{script.parent}:ro", command)
            self.assertIn("start difficulty 1", script.read_text())
            file, _, target = command[command.index("--file") + 1].partition("=")
            fixture = Path(file)
            self.assertEqual(target, "config.ini")
            self.assertEqual(fixture.read_text(), "[game]\nrank=easy\n")
            self.assertIn(f"{fixture.parent}:{fixture.parent}:ro", command)
            index = command.index(str(program))
            self.assertEqual(command[index + 1], "capture")
            Path(command[index + 2]).write_bytes(b"captured case")
            return subprocess.CompletedProcess(command, 0)

        with (
            mock.patch.object(HARNESS.subprocess, "run", capture),
            mock.patch.object(HARNESS.shutil, "which", return_value=None),
        ):
            self.assertEqual(
                HARNESS.main(
                    [
                        "recapture",
                        "th03",
                        str(self.source),
                        str(destination),
                        "--backend",
                        "dosbox",
                        "--data",
                        str(image),
                        "--program",
                        str(program),
                        "--out",
                        str(output),
                        "--shots",
                        "30",
                    ]
                ),
                0,
            )
        self.assertEqual(destination.read_bytes(), b"captured case")

    def test_splits_no_description(self) -> None:
        lines = ["frames 1", "# not a description", "1 shot"]
        self.assertEqual(HARNESS.split_description(lines), ([], lines))


class AttachTest(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        self.case = self.dir / "case.othtc"
        with zipfile.ZipFile(self.case, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("case.ini", CASE_INI)
            archive.writestr("inputs.txt", INPUTS)
            archive.writestr("state.bin", b"rows")
        self.plan = self.dir / "plan.txt"
        self.plan.write_text("game th06\n")

    def entries(self) -> dict[str, bytes]:
        raw = self.case.read_bytes()
        return {name: local for name, local, _ in HARNESS.zip_records(raw)}

    def test_keeps_the_other_entries(self) -> None:
        before = self.entries()
        HARNESS.main(["attach", str(self.case), f"plan.txt=plan:{self.plan}"])
        after = self.entries()
        self.assertEqual(after["inputs.txt"], before["inputs.txt"])
        self.assertEqual(after["state.bin"], before["state.bin"])
        with zipfile.ZipFile(self.case) as archive:
            self.assertIsNone(archive.testzip())
            self.assertEqual(archive.read("attach/plan.txt"), b"game th06\n")
            ini = archive.read("case.ini").decode()
        self.assertTrue(ini.startswith(CASE_INI.rstrip("\n")))
        self.assertTrue(ini.endswith("\n[attachments]\nplan.txt = plan\n"))

    def test_replaces_an_attachment(self) -> None:
        HARNESS.main(["attach", str(self.case), f"plan.txt=plan:{self.plan}"])
        self.plan.write_text("game th07\n")
        HARNESS.main(["attach", str(self.case), f"plan.txt=plan:{self.plan}"])
        with zipfile.ZipFile(self.case) as archive:
            self.assertEqual(archive.read("attach/plan.txt"), b"game th07\n")
            self.assertEqual(archive.read("case.ini").decode().count("plan.txt"), 1)

    def test_refuses_a_bad_role(self) -> None:
        with self.assertRaises(SystemExit):
            HARNESS.main(["attach", str(self.case), f"plan.txt=Plan:{self.plan}"])


class AudioTest(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.case = self.root / "case.othtc"
        with zipfile.ZipFile(self.case, "w") as archive:
            archive.writestr("audio.txt", "3 play th07_13b\n9 effect 4\n")
        self.run_dir = self.root / "run"
        self.run_dir.mkdir()

    def audio(self, *argv: str) -> tuple[int, str]:
        with mock.patch("sys.stdout", new_callable=io.StringIO) as out:
            status = HARNESS.main(["audio", str(self.case), *argv])
        return status, out.getvalue()

    def test_prints_the_events(self) -> None:
        self.assertEqual(self.audio(), (0, "3 play th07_13b\n9 effect 4\n"))

    def test_diffs_a_run(self) -> None:
        (self.run_dir / "audio.txt").write_text("9 effect 4\n")
        status, text = self.audio(str(self.run_dir))
        self.assertEqual(status, 1)
        self.assertIn("-3 play th07_13b\n", text)
        (self.run_dir / "audio.txt").write_text("3 play th07_13b\n9 effect 4\n")
        self.assertEqual(self.audio(str(self.run_dir))[0], 0)


if __name__ == "__main__":
    unittest.main()
