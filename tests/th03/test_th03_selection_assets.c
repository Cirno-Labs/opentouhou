#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/loaders/selection.h"

#include "core/base/arena.h"

#include <stdio.h>
#include <string.h>

static void M_Save(
    const char *const directory, const char *const name, const void *const data,
    const size_t size)
{
    char *const path = TestDir_Join(directory, name);
    TestDir_Write(path, data, size);
    Mem_Free(path);
}

static void M_Sprites(
    const char *const directory, const char *const name, const uint16_t width,
    const uint16_t height, const uint8_t count, const bool truncate)
{
    const uint16_t plane = width / 8 * height;
    const size_t size = 16 + (size_t)plane * 5 * count;
    uint8_t *const bytes = Mem_AllocZ(size);
    bytes[0] = (uint8_t)plane;
    bytes[1] = plane >> 8;
    bytes[2] = (uint8_t)width;
    bytes[3] = width >> 8;
    bytes[4] = (uint8_t)height;
    bytes[5] = height >> 8;
    bytes[10] = count;
    bytes[16] = bytes[16 + plane] = 0x80;
    M_Save(directory, name, bytes, size - (truncate ? 1 : 0));
    Mem_Free(bytes);
}

static void M_Files(const char *const directory, const uint8_t invalid)
{
    uint8_t palette[48] = { 1, 2, 3 };
    M_Save(directory, "TLSL.RGB", palette, invalid == 1 ? 47 : 48);
    uint8_t names[32 + 18 * 64 * 16 / 2] = { 'B', 'F', 'N', 'T', 0x1a, 3 };
    names[8] = 64;
    names[10] = 16;
    names[14] = invalid == 2 ? 16 : 17;
    names[32] = 0x12;
    M_Save(directory, "CHNAME.BFT", names, sizeof(names));
    for (size_t i = 0; i < 9; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02uSL.CD2", (unsigned)i * 2);
        M_Sprites(directory, path, 192, 192, 2, false);
    }
    M_Sprites(directory, "99SL.CDG", 192, 192, 1, false);
    M_Sprites(directory, "SLWIN.CDG", 128, 64, 1, false);
    M_Sprites(directory, "SLEX.CDG", 64, 64, 1, false);
    M_Sprites(
        directory, "SLEX.CD2", 32, invalid == 3 ? 32 : 44, 9, invalid == 4);
}

TEST(loads_selection_resources_into_allocator_owned_storage)
{
    char *const directory = TestDir_Prepare("complete");
    M_Files(directory, 0);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    ARENA arena;
    Arena_Init(&arena, "selection assets", 8 * 1024 * 1024);
    SELECTION_ASSETS assets;
    CHECK(Result_Ignore(
        SelectionAssets_Load(files, Arena_Allocator(&arena), &assets)));
    Vfs_Destroy(files);
    CHECK_EQ_INT(assets.palette[0].red, 17);
    CHECK_EQ_INT(assets.palette[0].green, 34);
    CHECK_EQ_INT(assets.palette[0].blue, 51);
    CHECK_EQ_INT(assets.extras.height, 44);
    CHECK_EQ_INT(assets.names.pixels[0], 1);
    CHECK_EQ_INT(assets.names.pixels[1], 2);
    for (size_t i = 0; i < 9; i++) {
        CHECK_EQ_INT(assets.portraits[i].count, 2);
        SPRITE_PIXEL pixel;
        CHECK(Result_Ignore(
            Sprites_GetPixel(&assets.portraits[i], 0, 0, 191, &pixel)));
        CHECK(pixel.clear);
        CHECK_EQ_INT(pixel.color, 1);
        CHECK(Result_Ignore(
            Sprites_GetPixel(&assets.portraits[i], 1, 0, 191, &pixel)));
        CHECK(!pixel.clear);
        CHECK_EQ_INT(pixel.color, 0);
    }
    Arena_Free(&arena);
    Mem_Free(directory);
}

TEST(rejects_short_palette_wrong_bank_geometry_and_truncated_planes)
{
    for (uint8_t invalid = 1; invalid <= 4; invalid++) {
        char *const directory = TestDir_Prepare("invalid");
        M_Files(directory, invalid);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
        ARENA arena;
        Arena_Init(&arena, "invalid selection assets", 8 * 1024 * 1024);
        SELECTION_ASSETS assets;
        CHECK(!Result_Ignore(
            SelectionAssets_Load(files, Arena_Allocator(&arena), &assets)));
        Vfs_Destroy(files);
        Arena_Free(&arena);
        Mem_Free(directory);
    }
}
