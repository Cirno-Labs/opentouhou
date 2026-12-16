"""Tests of tools/harness recapture: the input script that it rebuilds from a
case."""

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

        def capture(command: list[str], env=None) -> subprocess.CompletedProcess:
            path = Path(command[command.index("--script") + 1])
            scripts.append(path.read_text())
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


if __name__ == "__main__":
    unittest.main()
