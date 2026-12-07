#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/test_dir.h"
#include "th04/assets/loaders/pictures.h"
#include "th04/assets/loaders/sprites.h"
#include "th04/display/video.h"

#include "pc98/zun/palette.h"

static void M_Word(uint8_t *const bytes, const size_t at, const uint16_t value)
{
    bytes[at] = (uint8_t)value;
    bytes[at + 1] = (uint8_t)(value >> 8);
}

static size_t M_Cdg(uint8_t bytes[96], const uint8_t layout)
{
    memset(bytes, 0, 96);
    M_Word(bytes, 0, 8);
    M_Word(bytes, 2, 32);
    M_Word(bytes, 4, 2);
    M_Word(bytes, 6, 0x1234);
    M_Word(bytes, 8, 1);
    bytes[10] = 2;
    bytes[11] = layout;
    M_Word(bytes, 12, 0x5678);
    M_Word(bytes, 14, 0xabcd);
    const size_t planes = layout == CDG_COLORS //
        ? 4
        : layout == CDG_ALPHA //
            ? 1
            : 5;
    bytes[16 + 4] = 0x80;
    bytes[16 + planes * 8] = 0x40;
    if (layout == CDG_ALPHA_COLORS) {
        bytes[16 + 8 + 4] = 0x80;
        bytes[16 + 4 * 8 + 4] = 0x80;
    }
    return 16 + 2 * planes * 8;
}

static size_t M_Bfnt(
    uint8_t *const bytes, const uint16_t width, const uint16_t height,
    const uint16_t count)
{
    const size_t size = 32 + (size_t)width * height * count / 2;
    memset(bytes, 0, size);
    memcpy(bytes, "BFNT\x1a", 5);
    bytes[5] = 3;
    M_Word(bytes, 8, width);
    M_Word(bytes, 10, height);
    M_Word(bytes, 14, count - 1);
    return size;
}

TEST(packed_patterns_conversion_range_failure_and_retained_tail)
{
    uint8_t bytes[32 + 128 * 3];
    const size_t size = M_Bfnt(bytes, 16, 16, 3);
    for (size_t image = 0; image < 3; image++) {
        bytes[32 + image * 128] = 0x12;
        bytes[33 + image * 128] = 0x48;
    }
    bytes[32 + 2 * 128 + 2] = 0xf0;
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    PATTERN_BANK raw;
    CHECK(Result_Ignore(
        Sprites_LoadPatterns(&reader, &memory.allocator, 0, 0, &raw)));
    Reader_Close(&reader);
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    PATTERN_BANK converted;
    CHECK(Result_Ignore(
        Sprites_LoadPatterns(&reader, &memory.allocator, 1, 2, &converted)));
    Reader_Close(&reader);
    memset(bytes, 0xff, sizeof(bytes));
    CHECK_EQ_INT(converted.width, 16);
    CHECK_EQ_INT(converted.height, 16);
    CHECK_EQ_INT(converted.count, 3);
    CHECK(!raw.has_palette);
    CHECK(!converted.has_palette);
    CHECK(memcmp(converted.bytes, raw.bytes, 160) == 0);
    CHECK(memcmp(converted.bytes + 320, raw.bytes + 320, 160) == 0);
    const uint8_t *const packet = converted.bytes + 160;
    const uint8_t colors[] = { 1, 2, 4, 8 };
    for (size_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(packet[i * 34], 0x80);
        CHECK_EQ_INT(packet[i * 34 + 1], colors[i]);
        CHECK_EQ_INT(packet[i * 34 + 2], 0x80u >> i);
    }
    CHECK_EQ_INT(packet[136], 0);
    CHECK_EQ_INT(packet[137], 0);
    CHECK(memcmp(packet + 138, raw.bytes + 160 + 138, 22) == 0);
    Sprites_FreePatterns(&raw, &memory.allocator);
    Sprites_FreePatterns(&converted, &memory.allocator);
    Sprites_FreePatterns(&converted, &memory.allocator);
    CHECK_EQ_INT(memory.live_bytes, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
}

TEST(packed_patterns_empty_conversion_and_invalid_inputs)
{
    uint8_t bytes[32 + 128];
    size_t size = M_Bfnt(bytes, 16, 16, 1);
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    READER reader;
    PATTERN_BANK bank;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    CHECK(Result_Ignore(
        Sprites_LoadPatterns(&reader, &memory.allocator, 0, 1, &bank)));
    CHECK_EQ_INT(bank.bytes[0], 0);
    CHECK_EQ_INT(bank.bytes[1], 0);
    Sprites_FreePatterns(&bank, &memory.allocator);
    Reader_Close(&reader);
    for (size_t length = 0; length < size; length++) {
        Reader_OpenBuffer(&reader, bytes, length, nullptr);
        CHECK(!Result_Ignore(
            Sprites_LoadPatterns(&reader, &memory.allocator, 0, 1, &bank)));
        CHECK(bank.bytes == nullptr);
        CHECK_EQ_INT(bank.count, 0);
        Reader_Close(&reader);
    }
    const uint16_t ranges[][2] = {
        { 1, 1 },
        { UINT16_MAX, 2 },
        { 0, UINT16_MAX },
    };

    for (size_t i = 0; i < 3; i++) {
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        CHECK(!Result_Ignore(Sprites_LoadPatterns(
            &reader, &memory.allocator, ranges[i][0], ranges[i][1], &bank)));
        CHECK(bank.bytes == nullptr);
        Reader_Close(&reader);
    }
    size = M_Bfnt(bytes, 8, 2, 1);
    bytes[32] = 0x19;
    for (uint16_t converted = 0; converted < 2; converted++) {
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        CHECK_EQ_INT(
            Result_Ignore(Sprites_LoadPatterns(
                &reader, &memory.allocator, 0, converted, &bank)),
            converted == 0);
        if (converted == 0) {
            CHECK_EQ_INT(bank.bytes[0], 0xc0);
            CHECK_EQ_INT(bank.bytes[2], 0xc0);
            CHECK_EQ_INT(bank.bytes[8], 0x40);
        }
        Sprites_FreePatterns(&bank, &memory.allocator);
        Reader_Close(&reader);
    }
    bytes[5] = 0;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    CHECK(!Result_Ignore(
        Sprites_LoadPatterns(&reader, &memory.allocator, 0, 0, &bank)));
    Reader_Close(&reader);
    CHECK_EQ_INT(memory.live_blocks, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
}

TEST(packed_patterns_retain_raw_palette_without_importing_and_clear_on_failure)
{
    uint8_t bytes[32 + 48 + 128] = {};
    M_Bfnt(bytes, 16, 16, 1);
    bytes[5] = 0x83;
    for (size_t color = 0; color < 16; color++) {
        bytes[32 + color * 3] = color * 9 + 1;
        bytes[33 + color * 3] = 255 - color * 7;
        bytes[34 + color * 3] = color * 13 + 2;
    }
    bytes[80] = 0x12;
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    Palette_Init(Video_SetDac);
    const PALETTE_STATE before = *g_Palette;
    READER reader;
    PATTERN_BANK bank;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    CHECK(Result_Ignore(
        Sprites_LoadPatterns(&reader, &memory.allocator, 0, 1, &bank)));
    Reader_Close(&reader);
    CHECK(bank.has_palette);
    CHECK_EQ_INT(
        memcmp(g_Palette->colors, before.colors, sizeof(before.colors)), 0);
    CHECK_EQ_INT(g_Palette->tone, before.tone);
    CHECK_EQ_INT(g_Palette->output, before.output);
    CHECK_EQ_INT(bank.bytes[0], 0x80);
    memset(bytes, 255, sizeof(bytes));
    for (size_t color = 0; color < 16; color++) {
        CHECK_EQ_INT(bank.palette[color].red, 255 - color * 7);
        CHECK_EQ_INT(bank.palette[color].green, color * 13 + 2);
        CHECK_EQ_INT(bank.palette[color].blue, color * 9 + 1);
        CHECK_EQ_INT(bank.palette[color].alpha, color == 0 ? 0 : 255);
    }
    Sprites_FreePatterns(&bank, &memory.allocator);
    CHECK(!bank.has_palette);
    CHECK(bank.bytes == nullptr);
    CHECK_EQ_INT(bank.palette[15].red, 0);
    CHECK_EQ_INT(bank.palette[15].alpha, 0);
    Sprites_FreePatterns(&bank, &memory.allocator);
    memset(bytes, 0, sizeof(bytes));
    M_Bfnt(bytes, 16, 16, 1);
    bytes[5] = 0x83;
    for (size_t size = 0; size < sizeof(bytes); size++) {
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        CHECK(!Result_Ignore(
            Sprites_LoadPatterns(&reader, &memory.allocator, 0, 0, &bank)));
        CHECK(!bank.has_palette);
        CHECK(bank.bytes == nullptr);
        CHECK_EQ_INT(bank.palette[15].green, 0);
        Reader_Close(&reader);
    }
    CHECK_EQ_INT(memory.live_blocks, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
}

TEST(cdg_layouts_orientation_and_lifetime)
{
    for (uint8_t layout = 0; layout <= 2; layout++) {
        TEST_ALLOCATOR memory;
        TestAllocator_Init(&memory);
        uint8_t bytes[96];
        const size_t size = M_Cdg(bytes, layout);
        READER reader;
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        SPRITE_BANK bank;
        CHECK(
            Result_Ignore(Sprites_LoadCdg(&reader, &memory.allocator, &bank)));
        Reader_Close(&reader);
        memset(bytes, 0, sizeof(bytes));
        CHECK_EQ_INT(bank.width, 32);
        CHECK_EQ_INT(bank.height, 2);
        CHECK_EQ_INT(bank.count, 2);
        CHECK(bank.pixels[0].mask);
        CHECK_EQ_INT(
            bank.pixels[0].color,
            layout == CDG_ALPHA //
                ? 0
                : layout == CDG_COLORS //
                    ? 1
                    : 9);
        CHECK_EQ_INT(bank.pixels[1].mask, layout == CDG_COLORS);
        CHECK(bank.pixels[64 + 32 + 1].mask);
        Sprites_Free(&bank, &memory.allocator);
        Sprites_Free(&bank, &memory.allocator);
        CHECK_EQ_INT(memory.live_bytes, 0);
        CHECK_EQ_INT(memory.size_errors, 0);
    }
}

TEST(cdg_truncation_and_invalid_geometry_allocate_nothing)
{
    uint8_t bytes[96];
    const size_t size = M_Cdg(bytes, CDG_ALPHA_COLORS);
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    for (size_t length = 0; length < size; length++) {
        READER reader;
        Reader_OpenBuffer(&reader, bytes, length, nullptr);
        SPRITE_BANK bank = { .width = 1 };
        CHECK(
            !Result_Ignore(Sprites_LoadCdg(&reader, &memory.allocator, &bank)));
        CHECK(bank.pixels == nullptr);
        CHECK_EQ_INT(bank.width, 0);
        Reader_Close(&reader);
    }
    const size_t offsets[] = { 0, 2, 4, 8, 10, 11 };
    for (size_t i = 0; i < sizeof(offsets) / sizeof(*offsets); i++) {
        M_Cdg(bytes, CDG_ALPHA_COLORS);
        bytes[offsets[i]] = offsets[i] == 11 ? 3 : 0;
        READER reader;
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        SPRITE_BANK bank;
        CHECK(
            !Result_Ignore(Sprites_LoadCdg(&reader, &memory.allocator, &bank)));
        Reader_Close(&reader);
    }
    CHECK_EQ_INT(memory.live_blocks, 0);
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
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    for (size_t length = 0; length < 182; length++) {
        READER reader;
        Reader_OpenBuffer(&reader, bytes, length, nullptr);
        TILE_IMAGES tiles;
        CHECK(!Result_Ignore(
            Sprites_LoadTiles(&reader, &memory.allocator, &tiles)));
        CHECK(tiles.pixels == nullptr);
        Reader_Close(&reader);
    }
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    TILE_IMAGES tiles;
    CHECK(Result_Ignore(Sprites_LoadTiles(&reader, &memory.allocator, &tiles)));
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
    Sprites_FreeTiles(&tiles, &memory.allocator);
    CHECK_EQ_INT(memory.live_bytes, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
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
        const bool ok = Result_Ignore(Sprites_LoadMasks(&reader, &masks));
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
    Pictures_Free(&image, &g_HeapAllocator);
    Vfs_Destroy(files);
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(picture_load_free_and_truncated_stream)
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
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    PI_IMAGE image;
    CHECK(Result_Ignore(
        Pictures_Load(files, "TEST.PI", &memory.allocator, &image)));
    CHECK_EQ_INT(image.width, 2);
    CHECK_EQ_INT(image.height, 1);
    CHECK_EQ_INT(image.pixels[0], 1);
    CHECK_EQ_INT(image.pixels[1], 14);
    Pictures_Free(&image, &memory.allocator);
    Pictures_Free(&image, &memory.allocator);
    CHECK_EQ_INT(memory.live_bytes, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
    for (size_t size = 0; size < sizeof(bytes); size++) {
        TestDir_Write(path, bytes, size);
        CHECK(!Result_Ignore(
            Pictures_Load(files, "TEST.PI", &memory.allocator, &image)));
        CHECK(image.pixels == nullptr);
        CHECK_EQ_INT(memory.live_blocks, 0);
    }
    Vfs_Destroy(files);
    Mem_Free(path);
    Mem_Free(directory);
}
