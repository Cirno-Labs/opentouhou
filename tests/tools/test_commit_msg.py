"""Tests of tools/lint/check_commit_msg."""

import importlib.machinery
import importlib.util
import tempfile
import unittest
from pathlib import Path

CHECK = Path(__file__).resolve().parents[2] / "tools" / "lint" / "check_commit_msg"

LOADER = importlib.machinery.SourceFileLoader("check_commit_msg", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def check(message: str) -> int:
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "COMMIT_EDITMSG"
        path.write_text(message, encoding="utf-8")
        return MODULE.main(["check_commit_msg", str(path)])


class CommitMsgTest(unittest.TestCase):
    def test_plain_message_passes(self) -> None:
        self.assertEqual(check("th02/hud: add the panel\n\nDraw the panel.\n"), 0)

    def test_trailers_fail(self) -> None:
        for trailer in (
            "Co-Authored-By: Someone <someone@example.com>",
            "co-authored-by: Someone <someone@example.com>",
            "Signed-off-by: Someone <someone@example.com>",
        ):
            with self.subTest(trailer=trailer):
                message = f"th02/hud: add the panel\n\nDraw the panel.\n\n{trailer}\n"
                self.assertEqual(check(message), 1)

    def test_bad_subject_fails(self) -> None:
        self.assertEqual(check("feat: add the panel\n"), 1)


if __name__ == "__main__":
    unittest.main()
