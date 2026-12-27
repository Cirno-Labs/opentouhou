"""Tests of tools/compare_retail/remote's source sync, in a local tree."""

import importlib.machinery
import importlib.util
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "tools" / "compare_retail" / "remote"

LOADER = importlib.machinery.SourceFileLoader("compare_retail_remote", str(TOOL))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def write(root: Path, names: list[str]) -> None:
    for name in names:
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(name)


def files(root: Path) -> list[str]:
    return sorted(
        p.relative_to(root).as_posix()
        for p in root.rglob("*")
        if p.is_file() and ".git" not in p.relative_to(root).parts
    )


@unittest.skipIf(
    any(shutil.which(tool) is None for tool in ("bash", "tar", "git")),
    "needs bash, tar and git",
)
class UnpackScriptTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.temp)
        self.src = self.temp / "src"
        self.src.mkdir()

    def sync(self, names: list[str]) -> None:
        """Syncs a working tree of names into src, as remote does."""
        tree = self.temp / "tree"
        shutil.rmtree(tree, ignore_errors=True)
        tree.mkdir()
        write(tree, names)
        tar = self.temp / "tree.tar.gz"
        excludes = [f"--exclude={e}" for e in MODULE.SYNC_EXCLUDES]
        subprocess.run(
            ["tar", "-czf", str(tar), *excludes, "-C", str(tree), "."], check=True
        )
        script = "set -euo pipefail\n" + MODULE.unpack_script(str(self.src), str(tar))
        subprocess.run(["bash", "-c", script], check=True)

    def test_removes_the_files_that_git_removed_since_the_checkout(self) -> None:
        write(self.src, ["kept.c", "src/gone.c", "blob/icon.png"])
        git = ["git", "-C", str(self.src)]
        subprocess.run([*git, "init", "-q"], check=True)
        subprocess.run([*git, "add", "."], check=True)
        write(self.src, ["build/out.o", "notes.log"])

        self.sync(["kept.c", "src/new.c"])

        self.assertEqual(
            files(self.src),
            [
                MODULE.SYNC_LIST,
                "blob/icon.png",
                "build/out.o",
                "kept.c",
                "notes.log",
                "src/new.c",
            ],
        )

    def test_removes_the_files_of_the_last_sync_that_are_gone(self) -> None:
        self.sync(["kept.c", "src/strings.c", "src/strings.h"])
        self.sync(["kept.c", "src/text.c"])

        self.assertEqual(files(self.src), [MODULE.SYNC_LIST, "kept.c", "src/text.c"])
        self.assertEqual(
            (self.src / MODULE.SYNC_LIST).read_text().split(), ["kept.c", "src/text.c"]
        )


@unittest.skipIf(shutil.which("bash") is None, "needs bash")
class StagePatchesTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.temp)
        self.dst = self.temp / "patches"

    def stage(self, roots: list[str], pin: str = "") -> None:
        patches = ":".join(str(self.temp / root) for root in roots)
        lines = MODULE.stage_patches(str(self.dst), patches, pin)
        subprocess.run(["bash", "-c", "set -euo pipefail\n" + lines], check=True)

    def test_a_new_pin_stages_the_patches_again(self) -> None:
        write(self.temp / "thpatch", ["en/patch.ini"])
        pin = self.temp / "thpatch-mirror.txt"
        pin.write_text("version 1\n")
        self.stage(["thpatch"], str(pin))
        (self.dst / "en/stale.js").write_text("{}")
        self.stage(["thpatch"], str(pin))
        self.assertIn("en/stale.js", files(self.dst))
        pin.write_text("version 2\n")
        self.stage(["thpatch"], str(pin))
        self.assertEqual(files(self.dst), [".roots", "en/patch.ini"])

    def test_the_pinned_thcrap_patches_replace_the_repos(self) -> None:
        write(self.temp / "pinned/thcrap/repos", ["thpatch/lang_en/patch.js"])
        pin = self.temp / "thpatch-mirror.txt"
        pin.write_text("version 1\n")
        dst = self.temp / "thcrap/repos"
        write(dst, ["thpatch/repo.js"])
        repos = str(self.temp / "pinned/thcrap/repos")
        lines = MODULE.stage_thcrap_repos(str(dst), repos, str(pin))
        script = "set -euo pipefail\n" + lines
        subprocess.run(["bash", "-c", script], check=True)
        self.assertEqual(files(dst), [".pin", "thpatch/lang_en/patch.js"])
        (dst / "stale").write_text("")
        subprocess.run(["bash", "-c", script], check=True)
        self.assertIn("stale", files(dst))
        pin.write_text("version 2\n")
        subprocess.run(["bash", "-c", script], check=True)
        self.assertNotIn("stale", files(dst))

    def test_fetch_pinned_says_whether_the_cases_pin_thcrap_patches(self) -> None:
        harness = self.temp / "src/tools/harness"
        harness.parent.mkdir(parents=True)
        harness.write_text("import sys\nprint(sys.argv[1:], file=sys.stderr)\n")
        pin = self.temp / "thpatch-mirror.txt"
        script = MODULE.fetch_pinned(str(self.temp / "src"), str(pin), "/x", "/s")

        def run() -> str:
            out = subprocess.run(
                ["bash", "-c", script], check=True, capture_output=True, text=True
            )
            if out.stderr:
                self.assertIn("'--store', '/s'", out.stderr)
            return out.stdout.strip()

        self.assertEqual(run(), "unpinned")
        pin.write_text("version 1\nen " + "a" * 64 + "\n")
        self.assertEqual(run(), "pinned 0")
        pin.write_text("version 1\nthcrap.thpatch.lang_en " + "a" * 64 + "\n")
        self.assertEqual(run(), "pinned 1")

    def test_the_patches_are_checked_against_the_pin_before_staging(self) -> None:
        write(self.temp / "cases/th10", ["x.othtc"])
        harness = self.temp / "src/tools/harness"
        harness.parent.mkdir(parents=True)
        harness.write_text('import sys\nprint(" ".join(sys.argv[1:]))\n')
        script = MODULE.check_patches(
            str(self.temp / "src"),
            "/a/:/b",
            str(self.temp / "cases"),
            "th10",
            ["x.othtc", "/elsewhere/y.othtc"],
        )
        out = subprocess.run(
            ["bash", "-c", script], check=True, capture_output=True, text=True
        ).stdout
        self.assertEqual(
            out.split(),
            [
                "check-patches",
                "--patches",
                "/a:/b",
                str(self.temp / "cases/th10/x.othtc"),
                "/elsewhere/y.othtc",
            ],
        )

    def test_each_patch_comes_whole_from_the_first_root_that_has_it(self) -> None:
        write(self.temp / "thpatch", ["base_tsa/patch.ini", "en/patch.ini"])
        write(
            self.temp / "cases",
            [
                "base_tsa/patch.ini",
                "base_tsa/extra.js",
                "fix/patch.ini",
                "patches.ini",
                "notes/readme.txt",
            ],
        )
        self.stage(["thpatch"])
        self.assertEqual(
            files(self.dst), [".roots", "base_tsa/patch.ini", "en/patch.ini"]
        )
        self.stage(["thpatch", "cases"])
        self.assertEqual(
            files(self.dst),
            [".roots", "base_tsa/patch.ini", "en/patch.ini", "fix/patch.ini"],
        )


if __name__ == "__main__":
    unittest.main()
