"""Tests of tools/lint/check_commit_msg."""

import contextlib
import importlib.machinery
import importlib.util
import io
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

CHECK = Path(__file__).resolve().parents[2] / "tools" / "lint" / "check_commit_msg"

LOADER = importlib.machinery.SourceFileLoader("check_commit_msg", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def check(message: str, changes: dict[str, str] | None = None) -> int:
    """Check a message for a commit that sets the given versions."""
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "COMMIT_EDITMSG"
        path.write_text(message, encoding="utf-8")
        return MODULE.main(["check_commit_msg", str(path)], changes or {})


def check_errors(message: str, changes: dict[str, str]) -> str:
    """Check a message that has to fail and return the errors."""
    stderr = io.StringIO()
    with contextlib.redirect_stderr(stderr):
        code = check(message, changes)
    if code != 1:
        raise AssertionError(f"{message!r} passes")
    return stderr.getvalue()


RELEASE = "release: th06, othpatch\n\nth06 1.0.1\nothpatch 1.1.0\n"
RELEASED = {"th06": "1.0.1", "othpatch": "1.1.0"}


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


class ReleaseTest(unittest.TestCase):
    def test_release_commit_passes(self) -> None:
        self.assertEqual(check(RELEASE, RELEASED), 0)

    def test_range_and_fallback_subjects_pass(self) -> None:
        versions = {"th01": "1.0.1", "th02": "1.0.1", "th03": "1.0.1", "th05": "1.1.0"}
        body = "".join(f"{name} {version}\n" for name, version in versions.items())
        self.assertEqual(check("release: th01-th03, th05\n\n" + body, versions), 0)
        games = ("th01", "th02", "th04", "th05", "th07", "th08")
        versions = dict.fromkeys(games, "1.0.1") | {"othpatch": "2.0.0"}
        body = "".join(f"{name} {version}\n" for name, version in versions.items())
        self.assertEqual(check("release: multiple programs\n\n" + body, versions), 0)

    def test_dev_version_by_hand_passes(self) -> None:
        self.assertEqual(check("th10: start the port\n", {"th10": "0.1.0-dev"}), 0)

    def test_release_version_outside_a_release_commit_fails(self) -> None:
        errors = check_errors("th06: set the version\n", {"th06": "1.0.1"})
        self.assertIn("only a `release:` commit", errors)

    def test_unlisted_version_change_fails(self) -> None:
        errors = check_errors(RELEASE, RELEASED | {"th07": "1.0.1"})
        self.assertIn("th07/version.txt, which the body does not list", errors)

    def test_listed_program_without_change_fails(self) -> None:
        errors = check_errors(RELEASE, {"th06": "1.0.1"})
        self.assertIn("lists othpatch 1.1.0 but leaves its version.txt", errors)

    def test_other_version_than_listed_fails(self) -> None:
        errors = check_errors(RELEASE, RELEASED | {"th06": "1.0.2"})
        self.assertIn("sets its version.txt to 1.0.2", errors)

    def test_dev_version_in_a_release_fails(self) -> None:
        message = "release: th06\n\nth06 1.1.0-dev\n"
        errors = check_errors(message, {"th06": "1.1.0-dev"})
        self.assertIn("is not `program X.Y.Z`", errors)

    def test_subject_that_does_not_match_the_body_fails(self) -> None:
        message = "release: th06\n\nth06 1.0.1\nothpatch 1.1.0\n"
        errors = check_errors(message, RELEASED)
        self.assertIn("is `release: th06, othpatch`", errors)

    def test_body_out_of_series_order_fails(self) -> None:
        message = "release: th06, othpatch\n\nothpatch 1.1.0\nth06 1.0.1\n"
        errors = check_errors(message, RELEASED)
        self.assertIn("out of series order", errors)

    def test_program_listed_twice_fails(self) -> None:
        message = "release: th06, othpatch\n\nth06 1.0.1\nth06 1.0.1\nothpatch 1.1.0\n"
        errors = check_errors(message, RELEASED)
        self.assertIn("lists th06 twice", errors)

    def test_listed_name_that_is_no_program_fails(self) -> None:
        message = "release: th06, th6\n\nth06 1.0.1\nth6 1.0.1\n"
        errors = check_errors(message, {"th06": "1.0.1"})
        self.assertIn("lists th6, which is not a program", errors)
        self.assertNotIn("leaves its version.txt", errors)

    def test_release_without_body_fails(self) -> None:
        errors = check_errors("release: th06\n", {"th06": "1.0.1"})
        self.assertIn("lists `program X.Y.Z` in its body", errors)


class RevTest(unittest.TestCase):
    """Reads the changes of a commit with --rev, as the lint of a pull
    request does."""

    def test_rev_reads_the_versions_of_the_commit(self) -> None:
        # A git hook or a rebase --exec sets GIT_DIR, GIT_INDEX_FILE and the
        # like, which would point git at the repository that runs the tests.
        git_env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
        patcher = mock.patch.dict(os.environ, git_env, clear=True)
        patcher.start()
        self.addCleanup(patcher.stop)
        with tempfile.TemporaryDirectory() as directory:
            repo = Path(directory)

            def git(*args: str) -> str:
                command = ["git", "-C", str(repo), *args]
                result = subprocess.run(command, check=True, capture_output=True)
                return result.stdout.decode().strip()

            git("init", "-q")
            git("config", "user.name", "Test")
            git("config", "user.email", "test@example.com")
            git("config", "commit.gpgsign", "false")
            git("config", "core.hooksPath", str(repo / "no-hooks"))
            (repo / "src/th06").mkdir(parents=True)
            (repo / "src/th06/version.txt").write_text("1.0.0\n")
            git("add", "-A")
            git("commit", "-q", "-m", "release: th06\n\nth06 1.0.0")
            (repo / "src/th06/version.txt").write_text("1.0.1\n")
            git("commit", "-q", "-am", "release: th06\n\nth06 1.0.1")
            head = git("rev-parse", "HEAD")
            message = repo / "message"
            with contextlib.chdir(repo):
                for text, code in ((RELEASE, 1), ("release: th06\n\nth06 1.0.1\n", 0)):
                    message.write_text(text)
                    with contextlib.redirect_stderr(io.StringIO()):
                        result = MODULE.main(["check", "--rev", head, str(message)])
                    self.assertEqual(result, code, text)


if __name__ == "__main__":
    unittest.main()
