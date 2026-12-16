"""Tests of tests/run_cases.py, the runner of the Python tests."""

import contextlib
import importlib.machinery
import importlib.util
import io
import re
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

TESTS_DIR = Path(__file__).resolve().parents[1]

# tests/run_cases.py, loaded in this process so each case starts no Python.
LOADER = importlib.machinery.SourceFileLoader(
    "run_cases", str(TESTS_DIR / "run_cases.py")
)
RUN_CASES = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(RUN_CASES)

# A test module with a case of each status.
MODULE = """
import unittest


class FakeTest(unittest.TestCase):
    def test_passes(self):
        pass

    def test_fails(self):
        self.fail("no")

    def test_skips(self):
        self.skipTest("later")

    def test_fails_a_subtest(self):
        for i in range(2):
            with self.subTest(i=i):
                self.assertEqual(i, 0)
"""


class RunCasesTest(unittest.TestCase):
    def run_cases(self, source: str) -> tuple[int, str]:
        """Return the exit status and the standard output of run_cases on
        a test module of source."""
        directory = Path(self.enterContext(tempfile.TemporaryDirectory()))
        module = directory / "test_fake_cases.py"
        module.write_text(source)
        output = io.StringIO()
        with (
            unittest.mock.patch.object(sys, "argv", ["run_cases", str(module)]),
            unittest.mock.patch.object(sys, "path", list(sys.path)),
            unittest.mock.patch.dict(sys.modules),
            contextlib.redirect_stdout(output),
            contextlib.redirect_stderr(io.StringIO()),
        ):
            status = RUN_CASES.main()
        return status, output.getvalue()

    def test_prints_each_case_as_tests_test_c_does(self) -> None:
        status, output = self.run_cases(MODULE)
        self.assertEqual(status, 1)
        lines = output.splitlines()
        cases = [re.sub(r"  [0-9.]+ s$", "", line) for line in lines[:-1]]
        self.assertEqual(
            sorted(cases),
            [
                "  FAIL  FakeTest.test_fails",
                "  FAIL  FakeTest.test_fails_a_subtest",
                "  PASS  FakeTest.test_passes",
                "  SKIP  FakeTest.test_skips",
            ],
        )
        self.assertEqual(lines[-1], "1 passed, 2 failed, 1 skipped")

    def test_passes_when_no_case_fails(self) -> None:
        source = "import unittest\n\nclass T(unittest.TestCase):\n"
        source += "    def test_a(self):\n        pass\n"
        status, output = self.run_cases(source)
        self.assertEqual(status, 0)
        self.assertRegex(output, r"^  PASS  T\.test_a  [0-9]+\.[0-9]{3} s\n")


if __name__ == "__main__":
    unittest.main()
