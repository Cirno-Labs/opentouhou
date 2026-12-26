"""Tests of the program versions: tools/shared/versioning.py, tools/bump
and tools/lint/check_versions, above all for development versions such
as 0.1.0-dev."""

import contextlib
import importlib.machinery
import importlib.util
import io
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import ModuleType
from unittest import mock

TOOLS_DIR = Path(__file__).resolve().parents[2] / "tools"

sys.path.insert(0, str(TOOLS_DIR))

from shared import versioning
from shared.changelog import section


def load_tool(path: Path) -> ModuleType:
    """Load a tool, a script without .py, as a module."""
    loader = importlib.machinery.SourceFileLoader(path.name, str(path))
    module = importlib.util.module_from_spec(
        importlib.util.spec_from_loader(loader.name, loader)
    )
    loader.exec_module(module)
    return module


BUMP = load_tool(TOOLS_DIR / "bump")
CHECK_VERSIONS = load_tool(TOOLS_DIR / "lint" / "check_versions")

RELEASED = """# {program} changelog

## Unreleased

- Fixed a thing.

## 1.0.0 (2026-11-13)

- Added the program.
"""
IN_DEVELOPMENT = "# {program} changelog\n"


def write_program(
    repo: Path, program: str, version: str, changelog: str, pin: str | None = None
) -> None:
    (repo / "src" / program).mkdir(parents=True, exist_ok=True)
    (repo / "src" / program / "version.txt").write_text(f"{version}\n")
    if pin is not None:
        (repo / "src" / program / "othpatch.txt").write_text(f"{pin}\n")
    (repo / "docs" / program).mkdir(parents=True, exist_ok=True)
    (repo / "docs" / program / "CHANGELOG.md").write_text(
        changelog.format(program=program)
    )


def run(main, *args) -> tuple[int, str, str]:
    """Run the main function of a tool and return its exit code, output
    and error output."""
    stdout, stderr = io.StringIO(), io.StringIO()
    code = 0
    with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
        try:
            result = main(*args)
            code = result if isinstance(result, int) else 0
        except SystemExit as error:
            code = error.code
    if isinstance(code, str):
        stderr.write(code + "\n")
        code = 1
    return code or 0, stdout.getvalue(), stderr.getvalue()


class RepoTest(unittest.TestCase):
    """Gives each test a repository with othpatch 1.0.0, th06 1.0.0 and
    th99 0.1.0-dev."""

    def setUp(self) -> None:
        self.dir = tempfile.TemporaryDirectory()
        self.repo = Path(self.dir.name)
        write_program(self.repo, "othpatch", "1.0.0", RELEASED)
        write_program(self.repo, "th06", "1.0.0", RELEASED, pin="1.0.0")
        write_program(self.repo, "th99", "0.1.0-dev", IN_DEVELOPMENT, pin="1.0.0")
        for game in ("th06", "th99"):
            folder = self.repo / "tools/packaging" / game
            folder.mkdir(parents=True)
            (folder / f"o{game}_readme.txt").write_text("readme\n")
            (folder / "icon.png").write_bytes(b"png")
        patcher = mock.patch.dict(os.environ, {versioning.RELEASE_ENV: ""})
        patcher.start()
        self.addCleanup(patcher.stop)

    def tearDown(self) -> None:
        self.dir.cleanup()

    def read(self, path: str) -> str:
        return (self.repo / path).read_text()


class VersionTest(RepoTest):
    def test_dev_version_has_the_dev_suffix(self) -> None:
        self.assertTrue(versioning.is_dev("0.1.0-dev"))
        self.assertFalse(versioning.is_dev("1.0.0"))

    def test_program_version_accepts_dev_and_nothing_else(self) -> None:
        self.assertEqual(versioning.program_version("th99", self.repo), "0.1.0-dev")
        for text in ["0.1.0-rc1", "0.1.0-dev+abcdef0", "0.1.0-", "0.1"]:
            (self.repo / "src/th99/version.txt").write_text(f"{text}\n")
            with self.assertRaises(ValueError):
                versioning.program_version("th99", self.repo)

    def test_othpatch_pin_is_never_a_dev_version(self) -> None:
        (self.repo / "src/th99/othpatch.txt").write_text("1.0.0-dev\n")
        with self.assertRaises(ValueError):
            versioning.read_version(versioning.othpatch_pin_path("th99", self.repo))

    def git_commit(self, *args, **kwargs) -> subprocess.CompletedProcess:
        return subprocess.CompletedProcess(args, 0, "abcdef0\n", "")

    def test_build_adds_the_commit(self) -> None:
        with mock.patch.object(versioning.subprocess, "run", self.git_commit):
            self.assertEqual(
                versioning.generate_version("th06", self.repo), "1.0.0-dev+abcdef0"
            )
            self.assertEqual(
                versioning.generate_version("th99", self.repo), "0.1.0-dev+abcdef0"
            )

    def test_build_without_git_adds_no_commit(self) -> None:
        with mock.patch.object(versioning.subprocess, "run", side_effect=OSError):
            self.assertEqual(
                versioning.generate_version("th06", self.repo), "1.0.0-dev"
            )
            self.assertEqual(
                versioning.generate_version("th99", self.repo), "0.1.0-dev"
            )

    def test_release_build_of_a_dev_version_fails(self) -> None:
        with mock.patch.dict(os.environ, {versioning.RELEASE_ENV: "1"}):
            self.assertEqual(versioning.generate_version("th06", self.repo), "1.0.0")
            with self.assertRaisesRegex(ValueError, "th99 0.1.0-dev is a development"):
                versioning.generate_version("th99", self.repo)

    def test_release_build_compiles_a_dev_version_without_packaging_it(self) -> None:
        with mock.patch.dict(os.environ, {versioning.RELEASE_ENV: "1"}):
            self.assertEqual(versioning.build_version("th06", self.repo), "1.0.0")
            self.assertEqual(versioning.build_version("th99", self.repo), "0.1.0-dev")
            self.assertEqual(versioning.packaged_games(self.repo), ["th06"])

    def test_other_builds_package_dev_versions(self) -> None:
        with mock.patch.object(versioning.subprocess, "run", self.git_commit):
            self.assertEqual(
                versioning.build_version("th99", self.repo), "0.1.0-dev+abcdef0"
            )
        self.assertEqual(versioning.packaged_games(self.repo), ["th06", "th99"])

    def test_a_game_without_package_resources_is_not_packaged(self) -> None:
        write_program(self.repo, "th98", "0.1.0-dev", IN_DEVELOPMENT, pin="1.0.0")
        self.assertEqual(versioning.packaged_games(self.repo), ["th06", "th99"])
        self.assertEqual(
            versioning.unpackaged_reason("th98", self.repo),
            "it has no package resources yet",
        )

    def test_a_game_without_its_icon_is_not_packaged(self) -> None:
        (self.repo / "tools/packaging/th99/icon.png").unlink()
        self.assertEqual(versioning.packaged_games(self.repo), ["th06"])


class BumpTest(RepoTest):
    def bump(self, *args: str) -> tuple[int, str, str]:
        return run(BUMP.main, list(args), self.repo)

    def test_bump_to_a_dev_version_fails(self) -> None:
        code, _, stderr = self.bump("th06=1.1.0-dev")
        self.assertEqual(code, 1)
        self.assertIn("without -dev", stderr)
        self.assertEqual(self.read("src/th06/version.txt"), "1.0.0\n")

    def test_with_games_pins_a_dev_game_without_releasing_it(self) -> None:
        code, stdout, stderr = self.bump("othpatch=1.0.1", "--with-games")
        self.assertEqual(code, 0, stderr)
        self.assertEqual(self.read("src/th06/othpatch.txt"), "1.0.1\n")
        self.assertEqual(self.read("src/th06/version.txt"), "1.0.1\n")
        self.assertIn(
            "- Changed the packages to ship othpatch 1.0.1.",
            section(self.read("docs/th06/CHANGELOG.md"), "1.0.1"),
        )
        self.assertEqual(self.read("src/th99/othpatch.txt"), "1.0.1\n")
        self.assertEqual(self.read("src/th99/version.txt"), "0.1.0-dev\n")
        self.assertEqual(self.read("docs/th99/CHANGELOG.md"), "# th99 changelog\n")
        self.assertIn("Changed src/th99/othpatch.txt", stdout)
        self.assertNotIn("src/th99/version.txt", stdout)

    def test_first_release_of_a_dev_program(self) -> None:
        (self.repo / "docs/th99/CHANGELOG.md").write_text(
            "# th99 changelog\n\n## Unreleased\n\n- Added th99.\n"
        )
        code, _, stderr = self.bump("th99=0.1.0")
        self.assertEqual(code, 0, stderr)
        self.assertEqual(self.read("src/th99/version.txt"), "0.1.0\n")
        self.assertEqual(
            section(self.read("docs/th99/CHANGELOG.md"), "0.1.0"), "- Added th99."
        )

    def test_release_without_unreleased_changes_keeps_the_version(self) -> None:
        code, _, stderr = self.bump("th99=0.1.0")
        self.assertEqual(code, 1)
        self.assertIn("has no unreleased changes", stderr)
        self.assertEqual(self.read("src/th99/version.txt"), "0.1.0-dev\n")

    def test_several_programs_raise_their_patch(self) -> None:
        code, _, stderr = self.bump("th06", "othpatch")
        self.assertEqual(code, 0, stderr)
        self.assertEqual(self.read("src/th06/version.txt"), "1.0.1\n")
        self.assertEqual(self.read("src/othpatch/version.txt"), "1.0.1\n")
        self.assertEqual(
            section(self.read("docs/othpatch/CHANGELOG.md"), "1.0.1"),
            "- Fixed a thing.",
        )

    def test_minor_and_major_raise_their_part(self) -> None:
        code, _, stderr = self.bump("--minor", "th06", "othpatch=3.0.0")
        self.assertEqual(code, 0, stderr)
        self.assertEqual(self.read("src/th06/version.txt"), "1.1.0\n")
        self.assertEqual(self.read("src/othpatch/version.txt"), "3.0.0\n")

    def test_major_raises_the_major(self) -> None:
        (self.repo / "src/th06/version.txt").write_text("1.2.3\n")
        code, _, stderr = self.bump("--major", "th06")
        self.assertEqual(code, 0, stderr)
        self.assertEqual(self.read("src/th06/version.txt"), "2.0.0\n")

    def test_bare_dev_program_fails_before_any_change(self) -> None:
        code, _, stderr = self.bump("th06", "th99")
        self.assertEqual(code, 1)
        self.assertIn("th99 has the development version 0.1.0-dev", stderr)
        self.assertEqual(self.read("src/th06/version.txt"), "1.0.0\n")

    def test_empty_version_fails(self) -> None:
        code, _, stderr = self.bump("th06=")
        self.assertEqual(code, 1)
        self.assertIn("th06= names no version", stderr)
        self.assertEqual(self.read("src/th06/version.txt"), "1.0.0\n")

    def test_program_named_twice_fails(self) -> None:
        code, _, stderr = self.bump("th06", "th06=1.1.0")
        self.assertEqual(code, 1)
        self.assertIn("th06 is named twice", stderr)
        self.assertEqual(self.read("src/th06/version.txt"), "1.0.0\n")

    def test_with_games_raises_the_patch_of_other_games(self) -> None:
        code, _, stderr = self.bump("--minor", "othpatch", "--with-games")
        self.assertEqual(code, 0, stderr)
        self.assertEqual(self.read("src/othpatch/version.txt"), "1.1.0\n")
        self.assertEqual(self.read("src/th06/version.txt"), "1.0.1\n")

    def test_with_games_needs_othpatch(self) -> None:
        code, _, stderr = self.bump("th06", "--with-games")
        self.assertEqual(code, 1)
        self.assertIn("needs othpatch", stderr)

    def test_with_games_keeps_a_named_game_version(self) -> None:
        code, _, stderr = self.bump("othpatch", "th06=1.1.0", "--with-games")
        self.assertEqual(code, 0, stderr)
        self.assertEqual(self.read("src/th06/version.txt"), "1.1.0\n")
        self.assertIn(
            "- Changed the packages to ship othpatch 1.0.1.",
            section(self.read("docs/th06/CHANGELOG.md"), "1.1.0"),
        )

    def test_commit_releases_all_in_one_commit(self) -> None:
        # A git hook or a rebase --exec sets GIT_DIR, GIT_INDEX_FILE and the
        # like, which would point git at the repository that runs the tests.
        git_env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
        patcher = mock.patch.dict(os.environ, git_env, clear=True)
        patcher.start()
        self.addCleanup(patcher.stop)

        def git(*args: str) -> str:
            return subprocess.run(
                ["git", *args],
                cwd=self.repo,
                check=True,
                capture_output=True,
                text=True,
            ).stdout

        git("init", "-q")
        git("config", "user.name", "Test")
        git("config", "user.email", "test@example.com")
        git("config", "commit.gpgsign", "false")
        git("config", "core.hooksPath", str(self.repo / "no-hooks"))
        git("add", "-A")
        git("commit", "-q", "-m", "test: start")
        code, _, stderr = self.bump("othpatch", "--with-games", "--commit")
        self.assertEqual(code, 0, stderr)
        self.assertEqual(
            git("log", "-1", "--format=%B"),
            "release: th06, othpatch\n\nth06 1.0.1\nothpatch 1.0.1\n\n",
        )
        self.assertEqual(git("status", "--porcelain"), "")


class ReleaseMessageTest(unittest.TestCase):
    def test_consecutive_games_collapse_to_a_range(self) -> None:
        names = ["th07", "othpatch", "th02", "th01", "th03", "th04", "th06"]
        self.assertEqual(
            versioning.release_subject(names),
            "release: th01-th04, th06, th07, othpatch",
        )

    def test_long_subject_names_no_program(self) -> None:
        names = ["th01", "th03", "th05", "th07", "th09", "th11", "othpatch"]
        self.assertEqual(
            versioning.release_subject(names), "release: multiple programs"
        )

    def test_body_lists_each_program_in_series_order(self) -> None:
        message = versioning.release_message({"othpatch": "1.1.0", "th06": "1.0.2"})
        self.assertEqual(
            message, "release: th06, othpatch\n\nth06 1.0.2\nothpatch 1.1.0\n"
        )


class CheckVersionsTest(RepoTest):
    def check(self) -> tuple[int, str, str]:
        return run(CHECK_VERSIONS.main, self.repo)

    def test_dev_version_needs_no_changelog_section(self) -> None:
        code, _, stderr = self.check()
        self.assertEqual(code, 0, stderr)

    def test_dev_version_needs_a_changelog(self) -> None:
        (self.repo / "docs/th99/CHANGELOG.md").unlink()
        code, _, stderr = self.check()
        self.assertEqual(code, 1)
        self.assertIn("docs/th99/CHANGELOG.md does not exist", stderr)

    def test_other_pre_release_parts_fail(self) -> None:
        (self.repo / "src/th99/version.txt").write_text("0.1.0-beta\n")
        code, _, stderr = self.check()
        self.assertEqual(code, 1)
        self.assertIn("X.Y.Z-dev", stderr)

    def test_release_version_needs_a_changelog_section(self) -> None:
        (self.repo / "src/th99/version.txt").write_text("0.1.0\n")
        code, _, stderr = self.check()
        self.assertEqual(code, 1)
        self.assertIn("no section ## 0.1.0", stderr)


if __name__ == "__main__":
    unittest.main()
