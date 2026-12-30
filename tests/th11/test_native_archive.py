"""Exercise the TH11 native backend's stdin archive through real processes."""

import os
import subprocess
import tempfile
import unittest
from pathlib import Path


def program_command(variable: str) -> list[str]:
    path = os.environ[variable]
    if os.name != "nt" and Path(path).suffix.lower() == ".exe":
        return ["wine", path]
    return [path]


class NativeArchiveTest(unittest.TestCase):
    def run_native(
        self, size: str | None, data: bytes = b"", *, invalid_args: bool = False
    ) -> subprocess.CompletedProcess[bytes]:
        env = os.environ.copy()
        env.pop("TH11_ARCHIVE_STDIN_SIZE", None)
        if size is not None:
            env["TH11_ARCHIVE_STDIN_SIZE"] = size
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            script = root / "input.txt"
            script.write_text("frames 1\ninput 0 none\n", encoding="utf-8")
            args = program_command("TH11_NATIVE_SUBJECT")
            if not invalid_args:
                args += [
                    "capture", "case.othtc", "--data", ".",
                    "--out", "run", "--script", "input.txt",
                    "--headless",
                ]
            return subprocess.run(
                args, input=data, capture_output=True, env=env, cwd=root, timeout=10,
                check=False,
            )

    def fixture(self, *, version: bool = True) -> bytes:
        args = program_command("TH11_ARCHIVE_FIXTURE")
        if not version:
            args.append("without-version")
        return subprocess.run(
            args, capture_output=True, timeout=10, check=True
        ).stdout

    def assert_failure(
        self, result: subprocess.CompletedProcess[bytes], message: bytes
    ) -> None:
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn(message, result.stderr)

    def test_invalid_sizes(self) -> None:
        for size in ("", "0", "268435457", "999999999999999999999999",
                     "abc", "-1", "+1", " 1", "1 "):
            with self.subTest(size=size):
                self.assert_failure(
                    self.run_native(size), b"TH11_ARCHIVE_STDIN_SIZE"
                )

    def test_short_input(self) -> None:
        self.assert_failure(
            self.run_native("4", b"abc"), b"declared TH11 archive size"
        )

    def test_extra_input(self) -> None:
        self.assert_failure(
            self.run_native("3", b"abcd"), b"declared TH11 archive size"
        )

    def test_absent_size_uses_normal_lookup(self) -> None:
        self.assert_failure(self.run_native(None), b"th11.dat")

    def test_binary_archive_reaches_loading(self) -> None:
        data = self.fixture()
        for byte in (b"\r", b"\n", b"\x1a"):
            self.assertIn(byte, data)
        result = self.run_native(str(len(data)), data)
        self.assert_failure(result, b"sig.anm")
        self.assertNotIn(b"declared TH11 archive size", result.stderr)

    def test_archive_version_is_still_validated(self) -> None:
        data = self.fixture(version=False)
        self.assert_failure(
            self.run_native(str(len(data)), data),
            b"th11.dat has no th11_0100a.ver",
        )

    def test_pending_archive_survives_argument_failure(self) -> None:
        data = self.fixture()
        result = self.run_native(str(len(data)), data, invalid_args=True)
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertNotIn(b"declared TH11 archive size", result.stderr)
