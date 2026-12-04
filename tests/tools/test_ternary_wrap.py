"""Tests of tools/lint/check_ternary_wrap."""

import importlib.machinery
import importlib.util
import shutil
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHECK = ROOT / "tools" / "lint" / "check_ternary_wrap"

LOADER = importlib.machinery.SourceFileLoader("check_ternary_wrap", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def errors(text: str) -> list[int]:
    return [index for index, _ in MODULE.errors(text.split("\n"))]


def no_ops(text: str) -> list[int]:
    """Return the no-op //s of text, formatted with the repo's style."""
    with tempfile.TemporaryDirectory() as directory:
        shutil.copy(ROOT / ".clang-format", directory)
        path = Path(directory) / "file.c"
        return MODULE.file_no_ops(path, text.split("\n"))


class TernaryWrapTest(unittest.TestCase):
    def test_bare_comment_passes(self) -> None:
        text = (
            "    result = layout.plain //\n"
            "        ? Text_Measure(font, text, style, width, height)\n"
            "        : M_LayoutSize(&layout, style, width, height);\n"
        )
        self.assertEqual(errors(text), [])

    def test_chain_passes(self) -> None:
        text = (
            "    command = remove //\n"
            "        ? &m_Remove\n"
            "        : list //\n"
            "            ? &m_List\n"
            "            : &m_Run;\n"
        )
        self.assertEqual(errors(text), [])

    def test_nested_arm_fails(self) -> None:
        text = (
            "    move_y = (y < 72) //\n"
            "        ? 1\n"
            "        : (y > 108) ? -1 : (1 - (Random_RingU8() % 3));\n"
        )
        self.assertEqual(errors(text), [2])

    def test_flat_chain_fails(self) -> None:
        text = (
            "    selection = right\n"
            "        ? (selection + 1) % 3\n"
            "        : selection == 0 //\n"
            "        ? 2\n"
            "        : selection - 1;\n"
        )
        self.assertEqual(errors(text), [3])

    def test_bracketed_nested_arm_passes(self) -> None:
        text = "    image = state <= 256 //\n        ? (first ? 5 : 4)\n        : 3;\n"
        self.assertEqual(errors(text), [])

    def test_arm_spanning_lines_passes(self) -> None:
        text = (
            "    result = font != nullptr //\n"
            "        ? TextRaster_Glyph(\n"
            "              font, op->copy.glyph_index, &glyph)\n"
            '        : FAIL("Glyph has no loaded font");\n'
        )
        self.assertEqual(errors(text), [])

    def test_arguments_on_their_own_lines_pass(self) -> None:
        text = (
            "    fputs(\n"
            "        ok //\n"
            '            ? "done"\n'
            '            : "failed",\n'
            "        out);\n"
        )
        self.assertEqual(errors(text), [])

    def test_arms_in_a_bracket_fail(self) -> None:
        text = (
            "    level = envelope_level\n"
            "        + (stage == 0 //\n"
            "               ? step\n"
            "               : -(int)step);\n"
            "    return &mdrv->music\n"
            "                [(channel & 0x80) != 0 //\n"
            "                     ? channel & 7\n"
            "                     : 6];\n"
        )
        self.assertEqual(errors(text), [2, 6])
        self.assertEqual(MODULE.errors(text.split("\n"))[0][1], MODULE.BRACKET)

    def test_plain_arms_without_comment_pass(self) -> None:
        text = "    x = alignment == 1\n        ? left\n        : right;\n"
        self.assertEqual(errors(text), [])

    def test_aligned_arms_fail(self) -> None:
        text = (
            "    result = layout.plain ? Text_Measure(font, text)\n"
            "                          : M_LayoutSize(&layout);\n"
        )
        self.assertEqual(errors(text), [1])

    def test_comment_with_text_fails(self) -> None:
        text = "    x = cond // why\n        ? a\n        : b;\n"
        self.assertEqual(errors(text), [1])

    def test_off_grid_arm_fails(self) -> None:
        text = "    x = cond //\n          ? a\n          : b;\n"
        self.assertEqual(errors(text), [1])

    def test_other_colons_pass(self) -> None:
        text = (
            "    switch (x) {\n"
            "    case 1:\n"
            "        break;\n"
            "    }\n"
            "    uint8_t flag : 1;\n"
            "    __asm__ volatile(\n"
            '        "fsin"\n'
            '        : "=t"(result)\n'
            '        : "0"(x));\n'
            "#define M_SIGN(x)  \\\n"
            "    ((x) < 0       \\\n"
            "         ? -1      \\\n"
            "         : 1)\n"
        )
        self.assertEqual(errors(text), [])


@unittest.skipUnless(shutil.which(MODULE.CLANG_FORMAT), "needs clang-format")
class NoOpTest(unittest.TestCase):
    def test_needed_comment_passes(self) -> None:
        text = (
            "int f(int plain, int a, int b)\n"
            "{\n"
            "    return plain //\n"
            "        ? a + a + a + a + a + a + a + a + a + a + a + a + a + a + a\n"
            "        : b + b + b + b + b + b + b + b + b + b + b + b + b + b + b;\n"
            "}\n"
        )
        self.assertEqual(no_ops(text), [])

    def test_unneeded_comment_fails(self) -> None:
        text = (
            "void f(int alignment, float x0, float width, float advance)\n"
            "{\n"
            "    int x = alignment == 1 //\n"
            "        ? (int)(x0 + width - advance / 2.0f + x0 + width)\n"
            "        : (int)(x0 + width / 2.0f - advance / 4.0f + x0 + width);\n"
            "}\n"
        )
        self.assertEqual(no_ops(text), [2])

    def test_forced_wrap_fails(self) -> None:
        text = (
            "int f(int a, int b, int c)\n"
            "{\n"
            "    const int y = a //\n"
            "        ? b\n"
            "        : c;\n"
            "    return y;\n"
            "}\n"
        )
        self.assertEqual(no_ops(text), [2])

    def test_nested_comments_pass(self) -> None:
        text = (
            "int f(int position_y, int random)\n"
            "{\n"
            "    const int move_y = (position_y < 72) //\n"
            "        ? 1\n"
            "        : (position_y > 108) //\n"
            "            ? -1\n"
            "            : (1 - (random % 3));\n"
            "    return move_y;\n"
            "}\n"
        )
        self.assertEqual(no_ops(text), [])

    def test_cache_skips_unchanged_files(self) -> None:
        text = (
            "int f(int plain, int a, int b)\n"
            "{\n"
            "    return plain //\n"
            "        ? a + a + a + a + a + a + a + a + a + a + a + a + a + a + a\n"
            "        : b + b + b + b + b + b + b + b + b + b + b + b + b + b + b;\n"
            "}\n"
        )
        calls = []
        formatted = MODULE.formatted
        cache_file = MODULE.cache_file
        with tempfile.TemporaryDirectory() as directory:
            shutil.copy(ROOT / ".clang-format", directory)
            path = Path(directory) / "file.c"
            path.write_text(text)
            MODULE.formatted = lambda *args: calls.append(1) or formatted(*args)
            MODULE.cache_file = lambda: Path(directory) / "cache.json"
            try:
                self.assertEqual(MODULE.main([str(path)]), 0)
                self.assertEqual(len(calls), 1)
                self.assertEqual(MODULE.main([str(path)]), 0)
                self.assertEqual(len(calls), 1)
                path.write_text(text.replace("plain", "other"))
                self.assertEqual(MODULE.main([str(path)]), 0)
                self.assertEqual(len(calls), 2)
            finally:
                MODULE.formatted = formatted
                MODULE.cache_file = cache_file


if __name__ == "__main__":
    unittest.main()
