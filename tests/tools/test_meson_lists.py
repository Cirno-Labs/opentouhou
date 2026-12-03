"""Tests of tools/lint/check_meson_lists."""

import importlib.machinery
import importlib.util
import unittest
from pathlib import Path

CHECK = Path(__file__).resolve().parents[2] / "tools" / "lint" / "check_meson_lists"

LOADER = importlib.machinery.SourceFileLoader("check_meson_lists", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def errors(text: str) -> list[int]:
    return MODULE.errors(text.split("\n"))


class MesonListsTest(unittest.TestCase):
    def test_packed_file_list_fails(self) -> None:
        self.assertEqual(errors("sources = [\n  'game.c', 'fakes/data.c',\n]"), [1])
        self.assertEqual(errors("x = files('../a.c', 'th03_data.c')"), [0])

    def test_one_file_per_line_passes(self) -> None:
        self.assertEqual(errors("sources = [\n  'game.c',\n  'fakes/data.c',\n]"), [])

    def test_packed_name_and_argument_lists_pass(self) -> None:
        self.assertEqual(errors("foreach name : ['changelog', 'commit_msg']"), [])
        self.assertEqual(errors("args: ['--fast', '--seed', '1.5']"), [])

    def test_single_file_with_other_code_passes(self) -> None:
        self.assertEqual(
            errors("exe = executable('th06', 'main.c', link_with: lib)"), []
        )
        self.assertEqual(errors("x = configure_file(input: 'a.in', output: 'a.h')"), [])


if __name__ == "__main__":
    unittest.main()
