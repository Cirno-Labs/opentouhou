"""Tests of tools/lint/check_void_cast."""

import importlib.machinery
import importlib.util
import unittest
from pathlib import Path

CHECK = Path(__file__).resolve().parents[2] / "tools" / "lint" / "check_void_cast"

LOADER = importlib.machinery.SourceFileLoader("check_void_cast", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def errors(text: str) -> list[int]:
    return MODULE.errors(text.split("\n"))


class VoidCastTest(unittest.TestCase):
    def test_a_name_cast_to_void_fails(self) -> None:
        text = "    (void)from;\n    ( void ) reader ;\n(void)y;\n"
        self.assertEqual(errors(text), [0, 1, 2])

    def test_discarded_calls_and_unnamed_parameters_pass(self) -> None:
        text = (
            "static RESULT M_Begin(SCENE)\n"
            "    (void)Audio_Stop(audio);\n"
            "    [[maybe_unused]] volatile double y = x;\n"
            "    return (void *)name;\n"
        )
        self.assertEqual(errors(text), [])


if __name__ == "__main__":
    unittest.main()
