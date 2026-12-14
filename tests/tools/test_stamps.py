"""Tests of the stamps of cached checks: tools/shared/stamps.py,
tools/cached_run and tools/run_tests --cached."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parents[2] / "tools"

sys.path.insert(0, str(TOOLS_DIR))

from shared import stamps

BUILD_ID_NOTE = b"\x04\x00\x00\x00\x14\x00\x00\x00\x03\x00\x00\x00GNU\x00"


class ProgramBytesTest(unittest.TestCase):
    def test_leaves_out_the_version_commit(self) -> None:
        first = stamps.program_bytes(b"x 0.1.0-dev+abcdef0\0 y")
        second = stamps.program_bytes(b"x 0.1.0-dev+1234567\0 y")
        self.assertEqual(first, second)
        self.assertEqual(first, b"x 0.1.0-dev+\0 y")

    def test_keeps_a_release_version(self) -> None:
        self.assertNotEqual(
            stamps.program_bytes(b"1.2.0\0"), stamps.program_bytes(b"1.2.1\0")
        )

    def test_blanks_the_build_id(self) -> None:
        first = stamps.program_bytes(b"a" + BUILD_ID_NOTE + bytes(range(20)) + b"b")
        second = stamps.program_bytes(b"a" + BUILD_ID_NOTE + b"\xff" * 20 + b"b")
        self.assertEqual(first, second)
        self.assertEqual(first, b"a" + BUILD_ID_NOTE + b"\0" * 20 + b"b")


class RunKeyTest(unittest.TestCase):
    def setUp(self) -> None:
        self.dir = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.file = self.dir / "case"
        self.file.write_bytes(b"one")

    def test_follows_an_input(self) -> None:
        before = stamps.run_key(["data"], [], [self.file])
        self.file.write_bytes(b"two")
        self.assertNotEqual(before, stamps.run_key(["data"], [], [self.file]))

    def test_follows_a_text(self) -> None:
        self.assertNotEqual(
            stamps.run_key(["one"], [], [self.file]),
            stamps.run_key(["two"], [], [self.file]),
        )

    def test_follows_a_directory(self) -> None:
        before = stamps.run_key([], [], [self.dir])
        (self.dir / "other").write_bytes(b"")
        self.assertNotEqual(before, stamps.run_key([], [], [self.dir]))

    def test_follows_a_stat(self) -> None:
        before = stamps.run_key([], [], [], [self.dir])
        os.utime(self.file, ns=(0, 0))
        self.assertNotEqual(before, stamps.run_key([], [], [], [self.dir]))

    @unittest.skipUnless(sys.platform == "linux", "only Linux takes any bytes")
    def test_takes_a_name_that_is_not_utf8(self) -> None:
        (self.dir / os.fsdecode(b"\x93\x8c.dat")).write_bytes(b"")
        stamps.run_key([], [], [self.dir], [self.dir])

    def test_refuses_a_missing_input(self) -> None:
        missing = self.dir / "missing"
        for inputs in ([[], [missing], []], [[missing], [], []], [[], [], [missing]]):
            programs, files, stats = inputs
            with self.assertRaises(stamps.MissingInput):
                stamps.run_key([], programs, files, stats)


class CachedRunTest(unittest.TestCase):
    def setUp(self) -> None:
        self.dir = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.stamp = self.dir / "stamps" / "case.stamp"
        self.input = self.dir / "case"
        self.input.write_bytes(b"one")
        self.count = self.dir / "count"

    def run_tool(self, status: int) -> int:
        """Run cached_run on a command that counts its runs and exits with
        status."""
        script = (
            "import sys; from pathlib import Path; p = Path(sys.argv[1]);"
            " p.write_text(p.read_text() + 'x' if p.exists() else 'x');"
            " sys.exit(int(sys.argv[2]))"
        )
        command = [sys.executable, "-c", script, str(self.count), str(status)]
        tool = [sys.executable, str(TOOLS_DIR / "cached_run"), "run", str(self.stamp)]
        args = [*tool, "--input", str(self.input), "--", *command]
        return subprocess.run(args, check=False).returncode

    def runs(self) -> int:
        return len(self.count.read_text()) if self.count.exists() else 0

    def test_skips_a_run_that_passed(self) -> None:
        self.assertEqual(self.run_tool(0), 0)
        self.assertEqual(self.run_tool(0), 0)
        self.assertEqual(self.runs(), 1)

    def test_runs_again_after_a_change(self) -> None:
        self.run_tool(0)
        self.input.write_bytes(b"two")
        self.run_tool(0)
        self.assertEqual(self.runs(), 2)

    def test_refuses_a_missing_input(self) -> None:
        self.input.unlink()
        self.assertEqual(self.run_tool(0), 2)
        self.assertEqual(self.runs(), 0)
        self.assertFalse(self.stamp.exists())

    def test_prints_a_key(self) -> None:
        tool = [sys.executable, str(TOOLS_DIR / "cached_run"), "key"]
        args = [*tool, "--input", str(self.input), "--key", "data"]
        first = subprocess.run(args, capture_output=True, text=True, check=True)
        second = subprocess.run(args, capture_output=True, text=True, check=True)
        self.assertRegex(first.stdout, r"^[0-9a-f]{64}\n$")
        self.assertEqual(first.stdout, second.stdout)

    def test_keeps_no_stamp_after_a_failure(self) -> None:
        self.run_tool(0)
        self.input.write_bytes(b"two")
        self.assertEqual(self.run_tool(1), 1)
        self.assertFalse(self.stamp.exists())
        self.assertEqual(self.run_tool(1), 1)
        self.assertEqual(self.runs(), 3)


class RunTestsCachedTest(unittest.TestCase):
    """Runs tools/run_tests --cached on a build directory with one test, a
    shell script that counts its runs and exits with the status in a
    file."""

    def setUp(self) -> None:
        self.dir = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.build = self.dir / "build"
        (self.build / "meson-info").mkdir(parents=True)
        self.count = self.dir / "count"
        self.status = self.dir / "status"
        self.status.write_text("0")
        self.program = self.build / "tests" / "test_fake"
        self.program.parent.mkdir()
        self.write_program("")
        directories = {"build": str(self.build), "source": str(self.dir)}
        info = {"directories": directories}
        (self.build / "meson-info" / "meson-info.json").write_text(json.dumps(info))
        test = {
            "name": "fake",
            "suite": ["opentouhou:unit"],
            "cmd": [str(self.program)],
            "env": {},
            "workdir": None,
            "timeout": 30,
        }
        tests = json.dumps([test])
        (self.build / "meson-info" / "intro-tests.json").write_text(tests)

    def write_program(self, comment: str) -> None:
        lines = [
            "#!/bin/sh",
            f"# {comment}",
            f"echo x >> '{self.count}'",
            f"exit $(cat '{self.status}')",
        ]
        self.program.write_text("\n".join(lines) + "\n")
        self.program.chmod(0o755)

    def run_tests(self) -> str:
        tool = [sys.executable, str(TOOLS_DIR / "run_tests"), str(self.build)]
        args = [*tool, "--source", str(self.dir), "--cached"]
        result = subprocess.run(args, capture_output=True, text=True, check=False)
        return result.stdout

    def runs(self) -> int:
        return len(self.count.read_text().split()) if self.count.exists() else 0

    def test_caches_a_test_that_passed(self) -> None:
        self.assertIn("Ok: 1", self.run_tests())
        self.assertIn("Cached: 1", self.run_tests())
        self.assertEqual(self.runs(), 1)

    def test_runs_again_after_a_change(self) -> None:
        self.run_tests()
        self.write_program("changed")
        self.assertIn("Ok: 1", self.run_tests())
        self.assertEqual(self.runs(), 2)

    def test_keeps_no_stamp_after_a_failure(self) -> None:
        self.status.write_text("1")
        self.assertIn("Failed: 1", self.run_tests())
        self.assertIn("Failed: 1", self.run_tests())
        self.assertEqual(self.runs(), 2)
        self.assertFalse((self.build / "test-stamps" / "fake.stamp").exists())


if __name__ == "__main__":
    unittest.main()
