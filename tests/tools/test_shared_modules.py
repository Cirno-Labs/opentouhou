"""Tests of tools/lint/check_shared_modules."""

import contextlib
import importlib.machinery
import importlib.util
import io
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parents[2] / "tools"

loader = importlib.machinery.SourceFileLoader(
    "check_shared_modules", str(TOOLS_DIR / "lint" / "check_shared_modules")
)
spec = importlib.util.spec_from_loader(loader.name, loader)
CHECK = importlib.util.module_from_spec(spec)
loader.exec_module(CHECK)

PC98_MESON = """pc98_vsync_lib = static_library(
  'pc98_vsync',
  'vsync.c',
  implicit_include_directories: false,
)
pc98_pmd_lib = static_library(
  'pc98_pmd',
  'pmd/driver.c',
  'pmd/data.c',
  implicit_include_directories: false,
)
pc98_zun_pi_lib = static_library(
  'pc98_zun_pi',
  'zun/pi.c',
  implicit_include_directories: false,
)
"""
STG_MESON = """stg_random_lib = static_library(
  'stg_random',
  'random.c',
  implicit_include_directories: false,
)
"""
GAME_MESON = """th01_lib = static_library(
  'th01',
  'program.c',
  link_with: [
{links}  ],
)
"""


class CheckSharedModulesTest(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.repo = Path(temp.name)
        self.write("src/pc98/meson.build", PC98_MESON)
        self.write("src/stg/meson.build", STG_MESON)

    def write(self, path: str, text: str) -> None:
        """Write text to path below the repository."""
        target = self.repo / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text)

    def game(self, links: list[str], *includes: str) -> None:
        """Give th01 a meson.build with links and a file with includes."""
        self.write(
            "src/th01/meson.build",
            GAME_MESON.format(links="".join(f"    {name},\n" for name in links)),
        )
        self.write(
            "src/th01/program.c",
            "".join(f'#include "{header}"\n' for header in includes),
        )

    def run_check(self, *argv: str) -> tuple[int, str, str]:
        """Run the check on the repository; return its status and output."""
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = CHECK.main(list(argv), repo_dir=self.repo)
        return status, out.getvalue(), err.getvalue()

    def test_passes_when_links_match_includes(self) -> None:
        self.game(["pc98_pmd_lib", "pc98_vsync_lib"], "pc98/pmd.h", "pc98/vsync.h")
        self.assertEqual(self.run_check(), (0, "", ""))

    def test_header_in_module_directory_belongs_to_it(self) -> None:
        self.game(["pc98_pmd_lib"], "pc98/pmd/state.h")
        self.assertEqual(self.run_check()[0], 0)

    def test_includes_in_tests_and_replay_count(self) -> None:
        self.game(["pc98_vsync_lib", "pc98_zun_pi_lib"])
        self.write("tests/th01/test_th01_video.c", '#include "pc98/vsync.h"\n')
        self.write("replay/th01/harness.c", '#include "pc98/zun/pi.h"\n')
        self.assertEqual(self.run_check()[0], 0)

    def test_fails_on_an_included_module_not_linked(self) -> None:
        self.game([], "pc98/zun/pi.h")
        status, _, err = self.run_check()
        self.assertEqual(status, 1)
        self.assertIn("includes pc98/zun/pi but does not link pc98_zun_pi_lib", err)

    def test_fails_on_a_linked_module_not_included(self) -> None:
        self.game(["stg_random_lib"])
        status, _, err = self.run_check()
        self.assertEqual(status, 1)
        self.assertIn("links stg_random_lib but includes no header of it", err)

    def test_fails_on_a_header_of_no_library(self) -> None:
        self.game([], "pc98/missing.h")
        status, _, err = self.run_check()
        self.assertEqual(status, 1)
        self.assertIn("pc98/missing.h belongs to no shared library", err)

    def test_table_marks_what_each_game_links(self) -> None:
        self.game(["pc98_vsync_lib"], "pc98/vsync.h")
        status, out, _ = self.run_check("--table")
        self.assertEqual(status, 0)
        rows = {line.split()[0]: line.split()[1:] for line in out.splitlines()[1:]}
        self.assertEqual(out.splitlines()[0].split(), ["th01"])
        self.assertEqual(rows["pc98/vsync"], ["x"])
        self.assertEqual(rows["pc98/pmd"], [])
        self.assertEqual(rows["stg/random"], [])


if __name__ == "__main__":
    sys.exit(unittest.main())
