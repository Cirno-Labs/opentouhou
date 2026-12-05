"""Tests of tools/lint/check_trailing_comma."""

import importlib.machinery
import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHECK = ROOT / "tools" / "lint" / "check_trailing_comma"

LOADER = importlib.machinery.SourceFileLoader("check_trailing_comma", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def lines(text: str) -> list[int]:
    """Return the line of each `}` that the check flags in text."""
    return [text.count("\n", 0, offset) + 1 for offset in MODULE.errors(text)]


class TrailingCommaTest(unittest.TestCase):
    def test_one_line_initializer_passes(self) -> None:
        self.assertEqual(lines("static const int m_Table[] = { 1, 2, 3 };\n"), [])

    def test_trailing_comma_passes(self) -> None:
        text = "static const int m_Table[] = {\n    1,\n    2,\n};\n"
        self.assertEqual(lines(text), [])

    def test_closing_on_own_line_fails(self) -> None:
        text = "static const int m_Table[] = {\n    1,\n    2\n};\n"
        self.assertEqual(lines(text), [4])

    def test_packed_numbers_fail(self) -> None:
        text = "static const int m_Table[] = { 1, 2, 3,\n    4 };\n"
        self.assertEqual(lines(text), [2])

    def test_packed_strings_fail(self) -> None:
        text = 'static const char *m_Names[] = { "title", "result",\n    "staff" };\n'
        self.assertEqual(lines(text), [2])

    def test_packed_calls_fail(self) -> None:
        text = (
            "static const uint32_t m_Colors[] = { COLOR_ARGB(0, 1, 2, 3),\n"
            "    COLOR_ARGB(0, 4, 5, 6) };\n"
        )
        self.assertEqual(lines(text), [2])

    def test_nested_rows_fail(self) -> None:
        text = "static const int m_Rows[][2] = { { 1, 2 },\n    { 3, 4 } };\n"
        self.assertEqual(lines(text), [2])

    def test_compound_literal_fails(self) -> None:
        text = "    point = (POINT){ first,\n        second };\n"
        self.assertEqual(lines(text), [2])

    def test_block_passes(self) -> None:
        text = "void Run(void)\n{\n    Step()\n}\n"
        self.assertEqual(lines(text), [])

    def test_call_arguments_pass(self) -> None:
        text = "    Draw(first,\n        second);\n"
        self.assertEqual(lines(text), [])

    def test_unformatted_table_passes(self) -> None:
        text = (
            "// clang-format off\n"
            "static const int m_Table[] = { 1, 2,\n"
            "                               3, 4 };\n"
            "// clang-format on\n"
        )
        self.assertEqual(lines(text), [])

    def test_directive_inside_passes(self) -> None:
        text = "static const int m_Table[] = {\n    ROWS(ROW)\n#undef ROW\n};\n"
        self.assertEqual(lines(text), [])

    def test_comment_after_last_element_fails(self) -> None:
        text = "static const int m_Table[] = {\n    1, // one\n    2 // two\n};\n"
        self.assertEqual(lines(text), [4])


if __name__ == "__main__":
    unittest.main()
