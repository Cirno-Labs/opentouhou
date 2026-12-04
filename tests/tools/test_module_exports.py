"""Tests of the prefix rule of tools/lint/check_module_exports."""

import importlib.machinery
import importlib.util
import unittest
from pathlib import Path

CHECK = Path(__file__).resolve().parents[2] / "tools" / "lint" / "check_module_exports"

LOADER = importlib.machinery.SourceFileLoader("check_module_exports", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def names(text: str) -> list[tuple[str, bool]]:
    return [(name, function) for _, name, function in MODULE.exports(text.split("\n"))]


class ModuleExportsTest(unittest.TestCase):
    def test_exports_tell_functions_from_variables(self) -> None:
        text = (
            "static int m_Count;\n"
            "const DRAW *const g_Draw = &m_Draw;\n"
            "void Draw_Line(\n"
            "    int x)\n"
        )
        self.assertEqual(names(text), [("g_Draw", False), ("Draw_Line", True)])

    def test_function_needs_the_prefix_and_an_underscore(self) -> None:
        self.assertTrue(MODULE.prefixed("MusicRoom_Run", "MusicRoom", True))
        self.assertFalse(MODULE.prefixed("MusicRoomRun", "MusicRoom", True))
        self.assertFalse(MODULE.prefixed("Music_Run", "MusicRoom", True))

    def test_variable_is_the_view_or_a_named_global(self) -> None:
        self.assertTrue(MODULE.prefixed("g_Draw", "Draw", False))
        self.assertTrue(MODULE.prefixed("g_DrawClip", "Draw", False))
        self.assertFalse(MODULE.prefixed("g_Drawing", "Draw", False))
        self.assertFalse(MODULE.prefixed("g_Clip", "Draw", False))

    def test_variable_allowlist_keeps_its_historical_name(self) -> None:
        self.assertTrue(MODULE.prefixed("g_GameDesc", "Program", False, "program"))
        self.assertTrue(MODULE.prefixed("g_BossMima", "Mima", False, "mima"))
        self.assertFalse(MODULE.prefixed("g_GameDesc", "Program", False, "rika"))

    def test_scene_strategy_is_named_by_scene(self) -> None:
        self.assertTrue(
            MODULE.prefixed("g_SceneScoreEntry", "Scores", False, "scores", True)
        )
        self.assertFalse(
            MODULE.prefixed("g_SceneScoreEntry", "Scores", False, "scores")
        )
        self.assertFalse(MODULE.prefixed("g_Scene", "Scores", False, "scores", True))


if __name__ == "__main__":
    unittest.main()
