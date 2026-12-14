"""Tests of tools/lint/check_raw_pi."""

import importlib.machinery
import importlib.util
import tempfile
import unittest
from pathlib import Path

CHECK = Path(__file__).resolve().parents[2] / "tools" / "lint" / "check_raw_pi"

LOADER = importlib.machinery.SourceFileLoader("check_raw_pi", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def errors(text: str) -> list[int]:
    return MODULE.errors(text.split("\n"))


class RawPiTest(unittest.TestCase):
    def test_pi_multiples_fail(self) -> None:
        text = (
            "    angle += 3.1415927f;\n"
            "    angle = -1.5707964f;\n"
            "    { 0.5235988f, 2.0943952f },\n"
            "    const float turn = 2.0f * 3.14159265f;\n"
            "#define TAU 6.283185307179586\n"
            "    spread = 0.19634955f;\n"
            "    angle = 1.5708f;\n"
            "    angle += 1.2566371f;\n"
            "#define M_FOV 0.31415927f\n"
        )
        self.assertEqual(errors(text), [0, 1, 2, 3, 4, 5, 6, 7, 8])

    def test_pi_defines_fail(self) -> None:
        text = (
            "#define M_PI_2 1.5707964f\n"
            "#define M_HALF_PI (MATH_PI / 2)\n"
            "#define PI_F 3.0f\n"
        )
        self.assertEqual(errors(text), [0, 1, 2])

    def test_constants_other_values_and_names_pass(self) -> None:
        text = (
            "    angle += MATH_PI;\n"
            "    angle = -1.43117f + MATH_HALF_PI;\n"
            "    speed = 3.0f;\n"
            "    x = 1.0f;\n"
            "#define M_PIXEL_COUNT 640\n"
            "#define M_SPIN_FRAMES 40\n"
            "#define API_LEVEL 2\n"
            "    angle = MATH_TWO_PI; // 6.2831855f\n"
            "    angle = MATH_PI_RATIO(3, 4);\n"
        )
        self.assertEqual(errors(text), [])

    def test_marked_literals_pass(self) -> None:
        text = (
            "    a = -2.7488937f; // raw pi: 7/8 of the float pi\n"
            "    // raw pi: 7/12 of the float pi, an ulp above.\n"
            "    { -1.8325958f, 3.0f },\n"
            "    b = -2.7488937f;\n"
        )
        self.assertEqual(errors(text), [3])

    def test_check_fails_and_names_the_line(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "a.c"
            path.write_text("void F(void)\n{\n    angle = 0.7853982f;\n}\n")
            self.assertEqual(MODULE.main([str(path)]), 1)
            path.write_text("void F(void)\n{\n    angle = MATH_QUARTER_PI;\n}\n")
            self.assertEqual(MODULE.main([str(path)]), 0)


if __name__ == "__main__":
    unittest.main()
