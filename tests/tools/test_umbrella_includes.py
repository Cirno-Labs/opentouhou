"""Tests of tools/lint/check_umbrella_includes."""

import importlib.machinery
import importlib.util
import os
import tempfile
import unittest
from pathlib import Path

CHECK = (
    Path(__file__).resolve().parents[2] / "tools" / "lint" / "check_umbrella_includes"
)

LOADER = importlib.machinery.SourceFileLoader("check_umbrella_includes", str(CHECK))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)

FILES = {
    "src/th07/ecl.h": '#include "th07/ecl/file.h"\n',
    "src/th07/ecl/file.h": "RESULT Ecl_Load(const char *path);\n",
    "src/th07/ecl/vm.h": "void Ecl_RunEnemy(ENEMY *enemy);\n",
    "src/th06/enemy.h": '#include "th06/enemy/manager.h"\n',
    "src/th06/enemy/manager.h": "void Enemy_Spawn(ENEMY *enemy);\n",
    "src/th06/enemy/ecl/file.h": "RESULT EnemyEcl_Load(const char *path);\n",
    "src/th06/enemy/ecl/vars.h": "int32_t EnemyEcl_GetIntArg(ENEMY *enemy);\n",
    "src/th06/bullet.h": '#include "th06/bullet/core.h"\n',
    "src/th06/bullet/core.h": "void Bullet_Spawn(BULLET *bullet);\n",
    "src/th06/bullet/laser/laser.h": "void Laser_Spawn(LASER *laser);\n",
    "src/core/base.h": '#include "core/base/arena.h"\n',
    "src/core/base/arena.h": "void *Arena_Alloc(ARENA *arena, size_t size);\n",
    "src/core/base/array.h": "void Array_Push(ARRAY *array, const void *item);\n",
    "src/th07/scenes/title.h": "RESULT Title_Register(void);\n",
}


def errors(path: str, text: str) -> list[int]:
    return [index for index, _ in MODULE.errors(path, text.split("\n"))]


class UmbrellaIncludesTest(unittest.TestCase):
    def setUp(self) -> None:
        self.cwd = os.getcwd()
        self.root = tempfile.TemporaryDirectory()
        os.chdir(self.root.name)
        for name, text in FILES.items():
            Path(name).parent.mkdir(parents=True, exist_ok=True)
            Path(name).write_text(text, encoding="utf-8")
        MODULE.is_split.cache_clear()

    def tearDown(self) -> None:
        os.chdir(self.cwd)
        self.root.cleanup()

    def test_outside_include_of_a_split_module_fails(self) -> None:
        text = '#include "th07/ecl.h"\n#include "th07/ecl/file.h"\n'
        self.assertEqual(errors("src/th07/enemy.c", text), [1])

    def test_the_module_itself_may_include_its_parts(self) -> None:
        text = '#include "th07/ecl/file.h"\n'
        self.assertEqual(errors("src/th07/ecl/vm.c", text), [])
        self.assertEqual(errors("src/th07/ecl.h", text), [])

    def test_a_directory_of_several_prefixes_is_not_split(self) -> None:
        text = '#include "core/base/arena.h"\n'
        self.assertEqual(errors("src/th07/enemy.c", text), [])

    def test_a_directory_without_an_umbrella_is_not_split(self) -> None:
        text = '#include "th07/scenes/title.h"\n'
        self.assertEqual(errors("src/th07/scene.c", text), [])

    def test_outside_include_of_a_nested_part_fails(self) -> None:
        text = '#include "th06/enemy.h"\n#include "th06/enemy/ecl/file.h"\n'
        self.assertEqual(errors("src/th06/game_manager.c", text), [1])

    def test_a_test_may_include_a_part(self) -> None:
        text = '#include "th06/enemy/ecl/file.h"\n#include "th07/ecl/file.h"\n'
        self.assertEqual(errors("tests/th06/test_th06_enemy_ecl.c", text), [])

    def test_a_nested_part_may_include_its_siblings(self) -> None:
        text = '#include "th06/enemy.h"\n#include "th06/enemy/ecl/file.h"\n'
        self.assertEqual(errors("src/th06/enemy/ecl/vars.c", text), [])

    def test_a_nested_part_without_the_compound_prefix_is_not_split(self) -> None:
        text = '#include "th06/bullet/core.h"\n'
        self.assertEqual(errors("src/th06/item.c", text), [])


if __name__ == "__main__":
    unittest.main()
