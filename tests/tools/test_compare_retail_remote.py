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

    def stage(self, roots: list[str], pinned: str = "") -> None:
        patches = ":".join(str(self.temp / root) for root in roots)
        lines = MODULE.stage_patches(str(self.dst), patches, pinned)
        subprocess.run(["bash", "-c", "set -euo pipefail\n" + lines], check=True)

    def test_a_new_stamp_stages_the_patches_again(self) -> None:
        write(self.temp / "pinned", ["th06/lang_en.zip"])
        stamp = self.temp / "pinned/th06/lang_en.stamp"
        stamp.write_text("1")
        pinned = str(self.temp / "pinned")
        self.stage(["pinned"], pinned)
        (self.dst / "th06/stale.zip").write_text("")
        self.stage(["pinned"], pinned)
        self.assertIn("th06/stale.zip", files(self.dst))
        stamp.write_text("2")
        self.stage(["pinned"], pinned)
        self.assertEqual(files(self.dst), [".roots", "th06/lang_en.zip"])

    def test_the_pinned_thcrap_patches_replace_the_repos(self) -> None:
        lang_en = self.temp / "pinned/thcrap/repos/thpatch/lang_en"
        write(lang_en, ["patch.js"])
        (lang_en / "stamp.txt").write_text("1")
        dst = self.temp / "thcrap/repos"
        write(dst, ["thpatch/repo.js"])
        repos = str(self.temp / "pinned/thcrap/repos")
        lines = MODULE.stage_thcrap_repos(str(dst), repos)
        script = "set -euo pipefail\n" + lines
        subprocess.run(["bash", "-c", script], check=True)
        self.assertEqual(
            files(dst),
            [".stamps", "thpatch/lang_en/patch.js", "thpatch/lang_en/stamp.txt"],
        )
        (dst / "stale").write_text("")
        subprocess.run(["bash", "-c", script], check=True)
        self.assertIn("stale", files(dst))
        (lang_en / "stamp.txt").write_text("2")
        subprocess.run(["bash", "-c", script], check=True)
        self.assertNotIn("stale", files(dst))

    def test_fetch_pinned_says_whether_it_installed_thcrap_patches(self) -> None:
        harness = self.temp / "src/tools/harness"
        harness.parent.mkdir(parents=True)
        harness.write_text("import sys\nprint(sys.argv[1:], file=sys.stderr)\n")
        into = self.temp / "pinned"
        script = MODULE.fetch_pinned(str(self.temp / "src"), "/c", str(into), "/s")

        def run() -> str:
            out = subprocess.run(
                ["bash", "-c", script], check=True, capture_output=True, text=True
            )
            argv = ["fetch-pinned", str(into), "--cases", "/c", "--server", "/s"]
            self.assertIn(str(argv), out.stderr)
            return out.stdout.strip()

        self.assertEqual(run(), "")
        (into / "thcrap/repos").mkdir(parents=True)
        self.assertEqual(run(), "thcrap")

    def test_each_patch_comes_whole_from_the_first_root_that_has_it(self) -> None:
        write(self.temp / "thpatch", ["th06/base_tsa.zip", "th06/lang_en.zip"])
        write(
            self.temp / "cases",
            [
                "th06/base_tsa/patch.ini",
                "th06/base_tsa/extra.js",
                "th06/fix/patch.ini",
                "th06/lang_en.zip",
                "th06/notes/readme.txt",
                "th07/fix.zip",
                "th07/fix/patch.ini",
                "patches.ini",
            ],
        )
        self.stage(["thpatch"])
        self.assertEqual(
            files(self.dst), [".roots", "th06/base_tsa.zip", "th06/lang_en.zip"]
        )
        self.stage(["thpatch", "cases"])
        self.assertEqual(
            files(self.dst),
            [
                ".roots",
                "th06/base_tsa.zip",
                "th06/fix/patch.ini",
                "th06/lang_en.zip",
                "th07/fix.zip",
            ],
        )


if __name__ == "__main__":
    unittest.main()
