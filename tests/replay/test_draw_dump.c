#include "replay/harness/draw_dump.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"

TEST(a_vertex_writes_its_floats_as_bits_then_its_color)
{
    char *const dir = TestDir_Prepare("vertex");
    char *const path = TestDir_Join(dir, "draws.txt");
    FILE *const file = fopen(path, "wb");
    CHECK(file != nullptr);
    DrawDump_Vertex(file, 1.0f, -2.0f, 0.5f, 0.25f, 0.0f, 0x004ea778u);
    fclose(file);
    char *const text = TestDir_Read(path);
    CHECK(text != nullptr);
    CHECK_EQ_STR(
        text, "vertex 3f800000 c0000000 3f000000 3e800000 00000000 004ea778\n");
    Mem_Free(text);
    Mem_Free(path);
    Mem_Free(dir);
}

TEST(a_stage_writes_its_factor_then_its_operations)
{
    char *const dir = TestDir_Prepare("stage");
    char *const path = TestDir_Join(dir, "draws.txt");
    FILE *const file = fopen(path, "wb");
    CHECK(file != nullptr);
    DrawDump_Stage(file, 0xe0ffffffu, 4, 2, 3, 4, 2, 3);
    fclose(file);
    char *const text = TestDir_Read(path);
    CHECK(text != nullptr);
    CHECK_EQ_STR(text, "stage factor e0ffffff color 4 2 3 alpha 4 2 3\n");
    Mem_Free(text);
    Mem_Free(path);
    Mem_Free(dir);
}
