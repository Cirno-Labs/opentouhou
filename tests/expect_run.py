#!/usr/bin/env python3
"""Run a test program and check its exit status and the lines it prints.

Passes when the program exits with STATUS and prints every LINE as a
whole line of its standard output, less the time in seconds that ends
each case line of tests/test.c. The program and its arguments come
last, after --, so that a wrapper such as wine can go before it.
"""

import re
import subprocess
import sys

# The time that ends a case line of tests/test.c, as in "  0.123 s".
CASE_TIME = re.compile(r"  [0-9.]+ s$")


def main() -> int:
    if "--" not in sys.argv[2:] or sys.argv[-1] == "--":
        sys.stderr.write(
            f"Usage: {sys.argv[0]} STATUS [LINE...] -- PROGRAM [ARGS...]\n"
        )
        return 2

    status = int(sys.argv[1])
    separator = sys.argv.index("--", 2)
    expected = sys.argv[2:separator]
    result = subprocess.run(
        sys.argv[separator + 1 :], capture_output=True, text=True, check=False
    )
    lines = [CASE_TIME.sub("", line) for line in result.stdout.splitlines()]

    errors = []
    if result.returncode != status:
        errors.append(f"expected exit status {status}, got {result.returncode}")
    errors += [f"no line {line!r}" for line in expected if line not in lines]

    if errors:
        for error in errors:
            sys.stderr.write(f"{error}\n")
        sys.stderr.write("--- stdout\n" + result.stdout)
        sys.stderr.write("--- stderr\n" + result.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
