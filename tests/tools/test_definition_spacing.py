"""Tests of tools/lint/check_definition_spacing."""

import importlib.machinery
import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHECK = ROOT / "tools" / "lint" / "check_definition_spacing"

LOADER = importlib.machinery.SourceFileLoader("check_definition_spacing", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def errors(text: str) -> list[int]:
    """Return the lines after definitions that lack a blank line."""
    return [index + 1 for index in MODULE.errors(text.split("\n"))]


def switches(text: str) -> list[int]:
    """Return the variables that one of the other storage follows."""
    return [index + 1 for index in MODULE.switches(text.split("\n"))]


class DefinitionSpacingTest(unittest.TestCase):
    def test_definition_without_blank_fails(self) -> None:
        self.assertEqual(errors("struct A {\n    int a;\n};\nint b;\n"), [3])

    def test_definition_with_blank_passes(self) -> None:
        self.assertEqual(errors("struct A {\n    int a;\n};\n\nint b;\n"), [])

    def test_variables_of_one_storage_pass(self) -> None:
        text = "static int m_A;\nstatic const int m_B[2] = { 1, 2 };\n"
        self.assertEqual(switches(text), [])

    def test_blank_between_variables_of_one_storage_passes(self) -> None:
        text = "static int m_A;\n\nstatic const int m_B[2] = { 1, 2 };\n"
        self.assertEqual(switches(text), [])

    def test_storage_switch_without_blank_fails(self) -> None:
        text = "int g_A;\nstatic int m_B;\nextern int g_C;\n"
        self.assertEqual(switches(text), [1, 2])

    def test_storage_switch_with_blank_passes(self) -> None:
        text = "int g_A;\n\nstatic int m_B;\n"
        self.assertEqual(switches(text), [])

    def test_view_of_the_static_above_passes(self) -> None:
        text = "static A m_A;\nconst A *const g_A = &m_A;\nstatic int m_B;\n"
        self.assertEqual(switches(text), [2])

    def test_view_of_another_static_fails(self) -> None:
        text = "static A m_A;\nstatic int m_B;\nconst A *const g_A = &m_A;\n"
        self.assertEqual(switches(text), [2])

    def test_end_of_multi_line_statement_is_no_variable(self) -> None:
        text = "static const int m_A =\n    1;\nint g_B;\n"
        self.assertEqual(switches(text), [])

    def test_prototypes_are_no_variables(self) -> None:
        self.assertEqual(switches("void Run(void);\nstatic int m_A;\n"), [])

    def test_indented_variables_are_left_alone(self) -> None:
        self.assertEqual(switches("    int a;\n    static int b;\n"), [])


if __name__ == "__main__":
    unittest.main()
