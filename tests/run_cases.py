#!/usr/bin/env python3
"""Run the unittest cases of a test module and print the CPU time of each.

Prints a line for each case as tests/test.c does, as in
"  PASS  SlowTestsTest.test_passes  0.123 s", and the counts after
them, for tools/slow_tests to gate each case on its own: the start of
Python and the imports of the module count toward no case. Failures
print to stderr as unittest prints them. Exits with 1 when a case
failed.
"""

import importlib.util
import os
import sys
import unittest
from pathlib import Path
from typing import Any


def cpu_seconds() -> float:
    """Return the CPU seconds of this process and, outside Windows, of the
    children it has waited for, as tests/test.c counts a case."""
    times = os.times()
    return times.user + times.system + times.children_user + times.children_system


class CaseResult(unittest.TextTestResult):
    """Prints each case's status, name and time once it has run."""

    def __init__(self, *args: Any, **kwargs: Any) -> None:
        super().__init__(*args, **kwargs)
        self.status = "PASS"
        self.start = 0.0
        self.counts = {"PASS": 0, "FAIL": 0, "SKIP": 0}

    def startTest(self, test: unittest.TestCase) -> None:
        super().startTest(test)
        self.status = "PASS"
        self.start = cpu_seconds()

    def stopTest(self, test: unittest.TestCase) -> None:
        seconds = cpu_seconds() - self.start
        super().stopTest(test)
        self.counts[self.status] += 1
        # The id without its module: the class and the method.
        name = test.id().split(".", 1)[-1]
        print(f"  {self.status}  {name}  {seconds:.3f} s", flush=True)

    def addError(self, test: unittest.TestCase, err: Any) -> None:
        super().addError(test, err)
        self.status = "FAIL"

    def addFailure(self, test: unittest.TestCase, err: Any) -> None:
        super().addFailure(test, err)
        self.status = "FAIL"

    def addSubTest(
        self, test: unittest.TestCase, subtest: unittest.TestCase, err: Any
    ) -> None:
        super().addSubTest(test, subtest, err)
        if err is not None:
            self.status = "FAIL"

    def addUnexpectedSuccess(self, test: unittest.TestCase) -> None:
        super().addUnexpectedSuccess(test)
        self.status = "FAIL"

    def addSkip(self, test: unittest.TestCase, reason: str) -> None:
        super().addSkip(test, reason)
        self.status = "SKIP"


def main() -> int:
    if len(sys.argv) != 2:
        sys.stderr.write(f"Usage: {sys.argv[0]} TEST_MODULE\n")
        return 2
    path = Path(sys.argv[1]).resolve()
    # As if Python ran the module itself: its directory comes first.
    sys.path[0] = str(path.parent)
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[path.stem] = module
    spec.loader.exec_module(module)

    suite = unittest.defaultTestLoader.loadTestsFromModule(module)
    runner = unittest.TextTestRunner(verbosity=0, resultclass=CaseResult)
    result = runner.run(suite)
    passed, failed, skipped = result.counts.values()
    print(f"{passed} passed, {failed} failed, {skipped} skipped")
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main())
