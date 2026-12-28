"""Tests of tools/slow_tests and the testlog that tools/run_tests writes."""

import contextlib
import dataclasses
import importlib.machinery
import importlib.util
import io
import json
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path
from typing import Any

TOOLS_DIR = Path(__file__).resolve().parents[2] / "tools"

# tools/slow_tests, loaded in this process so each case starts no Python.
LOADER = importlib.machinery.SourceFileLoader(
    "slow_tests", str(TOOLS_DIR / "slow_tests")
)
SLOW_TESTS = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(SLOW_TESTS)


class SlowTestsTest(unittest.TestCase):
    """Runs the tools on a build directory of one test, a shell script
    that counts its runs in a file and exits with the status in another.
    With cases set it prints two cases as tests/test.c does: quick, and
    slow, which takes longer than the limit in the runs of slow_runs. The
    reruns of tools/slow_tests take the durations that slow_runs gives
    them rather than the clock's, so no case hangs on a margin."""

    def setUp(self) -> None:
        self.dir = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.build = self.dir / "build"
        (self.build / "meson-info").mkdir(parents=True)
        self.status = self.dir / "status"
        self.status.write_text("0")
        program = self.build / "test_fake"
        self.runs = self.dir / "runs"
        self.runs.write_text("0")
        # The runs, counted from 1, that take longer than the limit.
        self.slow_runs: set[int] = set()
        self.slow_runs_file = self.dir / "slow_runs"
        self.cases = self.dir / "cases"
        # The seconds that the test sleeps before it exits, when it exists.
        self.sleep = self.dir / "sleep"
        program.write_text(
            "#!/bin/sh\n"
            f"run=$(($(cat '{self.runs}') + 1))\n"
            f"echo $run > '{self.runs}'\n"
            f"if [ -e '{self.cases}' ]; then\n"
            '  echo "  PASS  quick  0.001 s"\n'
            f"  if grep -qx $run '{self.slow_runs_file}'; then\n"
            '    echo "  PASS  slow  9.000 s"\n'
            "  else\n"
            '    echo "  PASS  slow  0.100 s"\n'
            "  fi\n"
            "fi\n"
            f"if [ -e '{self.sleep}' ]; then sleep $(cat '{self.sleep}'); fi\n"
            f"exit $(cat '{self.status}')\n"
        )
        program.chmod(0o755)
        directories = {"build": str(self.build), "source": str(self.dir)}
        info = {"directories": directories}
        (self.build / "meson-info" / "meson-info.json").write_text(json.dumps(info))
        test = {
            "name": "fake",
            "suite": ["opentouhou:unit"],
            "cmd": [str(program)],
            "env": {},
            "workdir": None,
            "timeout": 30,
        }
        tests = json.dumps([test])
        (self.build / "meson-info" / "intro-tests.json").write_text(tests)
        self.testlog = self.build / "meson-logs" / "testlog.json"

    def write_testlog(self, duration: float, stdout: str = "") -> None:
        self.testlog.parent.mkdir()
        entry = {"name": "fake", "result": "OK", "duration": duration}
        entry["stdout"] = stdout
        self.testlog.write_text(json.dumps(entry) + "\n")

    def write_cases(self, slow: float) -> None:
        """Write a testlog of a slow binary whose case slow took slow
        seconds, and make the reruns print cases."""
        self.cases.touch()
        stdout = f"  PASS  quick  0.001 s\n  PASS  slow  {slow:.3f} s\n"
        self.write_testlog(9.0, stdout)

    def slow_tests(self, *flags: str) -> tuple[int, str]:
        """Return the exit status and the output of tools/slow_tests."""
        argv = ["slow_tests", str(self.build), *flags]
        self.slow_runs_file.write_text("".join(f"{run}\n" for run in self.slow_runs))
        output = io.StringIO()
        run_test = SLOW_TESTS.RUN_TESTS.run_test

        def timed_run(test: Any) -> Any:
            outcome = run_test(test)
            run = int(self.runs.read_text())
            seconds = 9.0 if run in self.slow_runs else 0.1
            return dataclasses.replace(outcome, seconds=seconds)

        with (
            unittest.mock.patch.object(sys, "argv", argv),
            unittest.mock.patch.object(SLOW_TESTS, "run_test", timed_run),
            contextlib.redirect_stdout(output),
        ):
            status = SLOW_TESTS.main()
        return status, output.getvalue()

    def test_run_tests_writes_each_duration_and_output(self) -> None:
        self.cases.touch()
        argv = ["run_tests", str(self.build), "--source", str(self.dir)]
        # run_tests reconfigures its stdout, which a StringIO cannot do.
        output = io.TextIOWrapper(io.BytesIO())
        with (
            unittest.mock.patch.object(sys, "argv", argv),
            contextlib.redirect_stdout(output),
        ):
            self.assertEqual(SLOW_TESTS.RUN_TESTS.main(), 0)
        entry = json.loads(self.testlog.read_text())
        self.assertEqual(entry["name"], "fake")
        self.assertEqual(entry["result"], "OK")
        self.assertLess(entry["duration"], 30)
        self.assertIn("  PASS  slow  0.100 s\n", entry["stdout"])

    def test_a_rerun_counts_cpu_time_and_not_waits(self) -> None:
        # The reruns of a test that sleeps take no CPU time to speak of,
        # so a loaded machine, which makes a test wait, cannot fail them.
        self.sleep.write_text("1")
        tests = SLOW_TESTS.RUN_TESTS.load_tests(self.build, self.dir, [])
        outcome = SLOW_TESTS.run_test(tests[0])
        self.assertEqual(outcome.status, "OK")
        self.assertLess(outcome.seconds, 0.2)

    def test_passes_without_a_slow_test(self) -> None:
        self.write_testlog(0.1)
        self.assertEqual(self.slow_tests()[0], 0)

    def test_passes_a_slow_test_that_is_quick_again(self) -> None:
        self.write_testlog(9.0)
        self.assertEqual(self.slow_tests()[0], 0)

    def test_counts_a_slow_test_by_its_fastest_rerun(self) -> None:
        # The first and last reruns take longer than the limit, the second
        # not.
        self.write_testlog(9.0)
        self.slow_runs = {1, 3}
        self.assertEqual(self.slow_tests()[0], 0)
        self.assertEqual(self.runs.read_text().strip(), "3")

    def test_lists_a_test_slow_in_every_rerun(self) -> None:
        self.write_testlog(9.0)
        status, output = self.slow_tests("--limit=0")
        self.assertEqual(status, 1)
        self.assertIn("9.00 s, then at best", output)

    def test_lists_a_slow_test_that_fails_again(self) -> None:
        self.write_testlog(9.0)
        self.status.write_text("1")
        status, output = self.slow_tests()
        self.assertEqual(status, 1)
        self.assertIn("fake", output)
        self.assertIn("9.00 s, then failed", output)

    def test_reads_the_cases_that_passed(self) -> None:
        output = "  PASS  a  0.250 s\nnoise  FAIL  b  9.000 s\n  SKIP  c  0.000 s\n"
        times = SLOW_TESTS.read_times("fake", 9.0, output)
        self.assertEqual(times, {("fake", "a"): 0.25})

    def test_reads_a_test_without_cases_as_a_whole(self) -> None:
        times = SLOW_TESTS.read_times("fake", 9.0, "Ran 3 tests\nOK\n")
        self.assertEqual(times, {("fake", None): 9.0})

    def test_passes_a_slow_binary_of_quick_cases(self) -> None:
        self.write_cases(0.1)
        self.assertEqual(self.slow_tests()[0], 0)
        self.assertEqual(self.runs.read_text().strip(), "0")

    def test_counts_a_slow_case_by_its_fastest_rerun(self) -> None:
        # The first and last reruns take longer than the limit, the second
        # not.
        self.write_cases(9.0)
        self.slow_runs = {1, 3}
        self.assertEqual(self.slow_tests()[0], 0)
        self.assertEqual(self.runs.read_text().strip(), "3")

    def test_lists_a_case_slow_in_every_rerun(self) -> None:
        self.write_cases(9.0)
        self.slow_runs = {1, 2, 3}
        status, output = self.slow_tests()
        self.assertEqual(status, 1)
        self.assertIn("fake: slow", output)
        self.assertIn("9.00 s, then at best 9.00 s", output)
        self.assertNotIn("quick", output)

    def test_lists_a_slow_case_that_fails_again(self) -> None:
        self.write_cases(9.0)
        self.status.write_text("1")
        status, output = self.slow_tests()
        self.assertEqual(status, 1)
        self.assertIn("fake: slow", output)
        self.assertIn("9.00 s, then failed", output)


if __name__ == "__main__":
    unittest.main()
