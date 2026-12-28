#include "tests/test.h"
#include "tests/test_image_edit.h"
#include "th05/assets/loaders/sprite_assets.h"

#include "core/base/arena.h"
#include "core/text/translation.h"
#include "pc98/translator/image.h"

#include <string.h>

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

TEST(cdg_layouts_orientation_and_lifetime)
{
    for (uint8_t layout = 0; layout <= 2; layout++) {
        ARENA memory;
        Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
        uint8_t bytes[96];
        const size_t size = M_Cdg(bytes, layout);
        READER reader;
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        SPRITE_BANK bank;
        CHECK(Result_Ignore(
            SpriteAssets_LoadCdg(&reader, Arena_Allocator(&memory), &bank)));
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
        Arena_Free(&memory);
    }
}

TEST(cdg_paste_clears_magenta_pixels_and_sets_the_nearest_color)
{
    uint8_t rgba[64 * 2 * 4] = {};
    const uint8_t first[] = {
        255, 0,  255, 255, // magenta
        250, 10, 0,   255, // nearest to red
    };
    memcpy(rgba, first, sizeof(first));
    const IMAGE image = { .width = 64, .height = 2, .pixels = rgba };
    VFS *const files = TestImageEdit_Begin("cdg_paste", "A.CDG", &image);
    TranslatorImage_Use(files, TRANSLATION_PATH);
    GFX_COLOR palette[16] = {};
    palette[6] = (GFX_COLOR) { 255, 0, 0, 255 };
    for (uint8_t layout = 0; layout <= 2; layout++) {
        ARENA memory;
        Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
        uint8_t bytes[96];
        const size_t size = M_Cdg(bytes, layout);
        READER reader;
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        SPRITE_BANK bank;
        CHECK(Result_Ignore(
            SpriteAssets_LoadCdg(&reader, Arena_Allocator(&memory), &bank)));
        Reader_Close(&reader);
        SpriteAssets_PasteCdg("A.CDG", &bank, palette);
        CHECK_EQ_INT(bank.pixels[0].mask, layout == CDG_COLORS);
        CHECK_EQ_INT(bank.pixels[0].color, layout == CDG_COLORS ? 1 : 0);
        CHECK(bank.pixels[1].mask);
        CHECK_EQ_INT(bank.pixels[1].color, layout == CDG_ALPHA ? 0 : 6);
        Arena_Free(&memory);
    }
    TranslatorImage_Use(nullptr, nullptr);
    TestImageEdit_End(files);
}

TEST(cdg_truncation_and_invalid_geometry_allocate_nothing)
{
    uint8_t bytes[96];
    const size_t size = M_Cdg(bytes, CDG_ALPHA_COLORS);
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    for (size_t length = 0; length < size; length++) {
        READER reader;
        Reader_OpenBuffer(&reader, bytes, length, nullptr);
        SPRITE_BANK bank = { .width = 1 };
        CHECK(!Result_Ignore(
            SpriteAssets_LoadCdg(&reader, Arena_Allocator(&memory), &bank)));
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
        CHECK(!Result_Ignore(
            SpriteAssets_LoadCdg(&reader, Arena_Allocator(&memory), &bank)));
        Reader_Close(&reader);
    }
    Arena_Free(&memory);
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
