#include "tests/test.h"
#include "tests/test_dir.h"
#include "th05/assets/loaders/pictures.h"
#include "th05/assets/loaders/sprite_assets.h"

#include "core/base/arena.h"

static void M_Word(uint8_t *const bytes, const size_t at, const uint16_t value)
{
    bytes[at] = (uint8_t)value;
    bytes[at + 1] = (uint8_t)(value >> 8);
}

TEST(mpn_planes_palette_truncation_and_trailing_bytes)
{
    uint8_t bytes[183] = { 'M', 'P', 'T', 'N', 0, 0 };
    bytes[6] = 0x1f;
    bytes[7] = 0xa2;
    bytes[8] = 0xf0;
    bytes[54] = 0x80;
    bytes[54 + 32 + 1] = 0x01;
    bytes[54 + 64 + 30] = 0x40;
    bytes[54 + 96 + 31] = 0x01;
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    for (size_t length = 0; length < 182; length++) {
        READER reader;
        Reader_OpenBuffer(&reader, bytes, length, nullptr);
        TILE_IMAGES tiles;
        CHECK(!Result_Ignore(
            SpriteAssets_LoadTiles(&reader, Arena_Allocator(&memory), &tiles)));
        CHECK(tiles.pixels == nullptr);
        Reader_Close(&reader);
    }
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    TILE_IMAGES tiles;
    CHECK(Result_Ignore(
        SpriteAssets_LoadTiles(&reader, Arena_Allocator(&memory), &tiles)));
    CHECK_EQ_INT(Reader_Remaining(&reader), 1);
    Reader_Close(&reader);
    CHECK_EQ_INT(tiles.count, 1);
    CHECK_EQ_INT(tiles.palette[0].red, 17);
    CHECK_EQ_INT(tiles.palette[0].green, 170);
    CHECK_EQ_INT(tiles.palette[0].blue, 255);
    CHECK_EQ_INT(tiles.pixels[0], 1);
    CHECK_EQ_INT(tiles.pixels[15], 2);
    CHECK_EQ_INT(tiles.pixels[15 * 16 + 1], 4);
    CHECK_EQ_INT(tiles.pixels[255], 8);
    Arena_Free(&memory);
}

TEST(mpn_last_index_is_a_word)
{
    static uint8_t bytes[54 + 512 * 128];
    memcpy(bytes, "MPTN", 4);
    M_Word(bytes, 4, 0x100);
    bytes[54 + 256 * 128 + 127] = 0x01;
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, 54 + 257 * 128, nullptr);
    TILE_IMAGES tiles = {};
    CHECK(Result_Ignore(
        SpriteAssets_LoadTiles(&reader, Arena_Allocator(&memory), &tiles)));
    Reader_Close(&reader);
    CHECK_EQ_INT(tiles.count, 257);
    CHECK_EQ_INT(tiles.pixels[256 * 256 + 255], 8);
    const uint16_t lasts[] = { 510, 511, UINT16_MAX };
    for (size_t i = 0; i < 3; i++) {
        M_Word(bytes, 4, lasts[i]);
        Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
        const bool ok = Result_Ignore(
            SpriteAssets_LoadTiles(&reader, Arena_Allocator(&memory), &tiles));
        CHECK_EQ_INT(ok, lasts[i] == 510);
        Reader_Close(&reader);
    }
    CHECK(tiles.pixels == nullptr);
    Arena_Free(&memory);
}

TEST(transition_mask_extents)
{
    uint8_t bytes[2049] = { 0x81 };
    bytes[2047] = 0x42;
    TRANSITION_MASKS masks = {};
    const size_t sizes[] = { 0, 2047, 2048, 2049 };
    for (size_t i = 0; i < 4; i++) {
        READER reader;
        Reader_OpenBuffer(&reader, bytes, sizes[i], nullptr);
        const bool ok = Result_Ignore(SpriteAssets_LoadMasks(&reader, &masks));
        CHECK_EQ_INT(ok, sizes[i] == 2048);
        Reader_Close(&reader);
    }
    CHECK_EQ_INT(masks.bytes[0][0], 0x81);
    CHECK_EQ_INT(masks.bytes[15][127], 0x42);
}

TEST(palette_range_and_missing_picture)
{
    char *const directory = TestDir_Prepare("images");
    char *const path = TestDir_Join(directory, "TEST.RGB");
    uint8_t bytes[49] = { 1, 2, 15 };
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, true)));
    GFX_COLOR colors[16] = {};
    TestDir_Write(path, bytes, 48);
    CHECK(Result_Ignore(Pictures_LoadPalette(files, "TEST.RGB", colors)));
    CHECK_EQ_INT(colors[0].red, 17);
    CHECK_EQ_INT(colors[0].green, 34);
    CHECK_EQ_INT(colors[0].blue, 255);
    const GFX_COLOR saved = colors[0];
    bytes[2] = 16;
    TestDir_Write(path, bytes, 48);
    CHECK(!Result_Ignore(Pictures_LoadPalette(files, "TEST.RGB", colors)));
    CHECK(memcmp(&saved, &colors[0], sizeof(saved)) == 0);
    TestDir_Write(path, bytes, 47);
    CHECK(!Result_Ignore(Pictures_LoadPalette(files, "TEST.RGB", colors)));
    TestDir_Write(path, bytes, 49);
    CHECK(!Result_Ignore(Pictures_LoadPalette(files, "TEST.RGB", colors)));
    PI_IMAGE image = { .width = 17 };
    CHECK(!Result_Ignore(
        Pictures_Load(files, "absent.pi", &g_HeapAllocator, &image)));
    CHECK_EQ_INT(image.width, 0);
    Vfs_Destroy(files);
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(picture_load_and_truncated_stream)
{
    const uint8_t bytes[] = {
        'P', 'i', 0x1a, 0, 0x80, 1, 2, 4, 'P',  'C',
        '9', '8', 0,    0, 0,    2, 0, 1, 0x7c, 0x80,
    };
    char *const directory = TestDir_Prepare("picture");
    char *const path = TestDir_Join(directory, "TEST.PI");
    TestDir_Write(path, bytes, sizeof(bytes));
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, true)));
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    PI_IMAGE image;
    CHECK(Result_Ignore(
        Pictures_Load(files, "TEST.PI", Arena_Allocator(&memory), &image)));
    CHECK_EQ_INT(image.width, 2);
    CHECK_EQ_INT(image.height, 1);
    CHECK_EQ_INT(image.pixels[0], 1);
    CHECK_EQ_INT(image.pixels[1], 14);
    for (size_t size = 0; size < sizeof(bytes); size++) {
        TestDir_Write(path, bytes, size);
        CHECK(!Result_Ignore(
            Pictures_Load(files, "TEST.PI", Arena_Allocator(&memory), &image)));
        CHECK(image.pixels == nullptr);
    }
    Vfs_Destroy(files);
    Mem_Free(path);
    Mem_Free(directory);
    Arena_Free(&memory);
}
