"""Tests of tools/harness recapture, the input script that it rebuilds from a
case, and of attach."""

import importlib.machinery
import importlib.util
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
        self.dir = Path(self.enterContext(tempfile.TemporaryDirectory()))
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


if __name__ == "__main__":
    unittest.main()
