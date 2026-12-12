#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/base/arena.h"
#include "core/io/reader.h"
#include "pc98/zun/bfnt.h"

#include <string.h>

static void M_Header(uint8_t *const bytes, const uint8_t color)
{
    memset(bytes, 0, 32);
    memcpy(bytes, "BFNT\x1a", 5);
    bytes[5] = color;
    bytes[6] = 0x16;
    bytes[8] = 8;
    bytes[10] = 2;
    bytes[14] = 1;
}

static RESULT M_Load(
    const void *const bytes, const size_t size, ARENA *const arena,
    BFNT *const sprites)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    const RESULT result = Bfnt_Load(&reader, Arena_Allocator(arena), sprites);
    Reader_Close(&reader);
    return result;
}

static void M_Word(uint8_t *const bytes, const size_t at, const uint16_t value)
{
    bytes[at] = (uint8_t)value;
    bytes[at + 1] = (uint8_t)(value >> 8);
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

TEST(color_pixels_and_embedded_palette_keep_the_original_component_order)
{
    uint8_t bytes[96] = {};
    M_Header(bytes, 0x83);
    bytes[35] = 0x20;
    bytes[36] = 0x70;
    bytes[37] = 0xf0;
    bytes[80] = 0x1f;
    bytes[88] = 0x23;
    ARENA arena;
    Arena_Create(&arena, "BFNT test", 8192);
    BFNT sprites;
    const bool loaded = Result_Log(
        M_Load(bytes, sizeof(bytes), &arena, &sprites), LOG_LEVEL_ERROR);
    CHECK(loaded);
    if (loaded) {
        CHECK_EQ_INT(sprites.width, 8);
        CHECK_EQ_INT(sprites.height, 2);
        CHECK_EQ_INT(sprites.count, 2);
        CHECK_EQ_INT(sprites.first, 0);
        CHECK_EQ_INT(sprites.bits_per_pixel, 4);
        CHECK(sprites.has_palette);
        CHECK_EQ_INT(sprites.pixels[0], 1);
        CHECK_EQ_INT(sprites.pixels[1], 15);
        CHECK_EQ_INT(sprites.pixels[16], 2);
        CHECK_EQ_INT(sprites.pixels[17], 3);
        CHECK_EQ_INT(sprites.palette[1].blue, 0x20);
        CHECK_EQ_INT(sprites.palette[1].red, 0x70);
        CHECK_EQ_INT(sprites.palette[1].green, 0xf0);
        CHECK_EQ_INT(sprites.palette[0].alpha, 0);
        CHECK_EQ_INT(sprites.palette[1].alpha, 255);
    }
    memset(bytes, 0, sizeof(bytes));
    if (loaded) {
        CHECK_EQ_INT(sprites.pixels[17], 3);
    }
    Arena_Free(&arena);
}

TEST(color_files_without_a_palette_keep_the_first_code_point)
{
    uint8_t bytes[37] = {};
    M_Header(bytes, 3);
    bytes[10] = 1;
    bytes[12] = bytes[14] = 10;
    memcpy(bytes + 32, "\x12\x34\x56\x70\x5a", 5);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    ARENA arena;
    Arena_Create(&arena, "BFNT test", 8192);
    BFNT sprites;
    const bool loaded = Result_Log(
        Bfnt_Load(&reader, Arena_Allocator(&arena), &sprites), LOG_LEVEL_ERROR);
    CHECK(loaded);
    if (loaded) {
        CHECK(!sprites.has_palette);
        CHECK_EQ_INT(sprites.bits_per_pixel, 4);
        CHECK_EQ_INT(sprites.first, 10);
        CHECK_EQ_INT(sprites.count, 1);
        for (size_t i = 0; i < 7; i++) {
            CHECK_EQ_INT(sprites.pixels[i], i + 1);
        }
        CHECK_EQ_INT(sprites.pixels[7], 0);
        CHECK_EQ_INT(Reader_ReadU8(&reader), 0x5a);
    }
    Reader_Close(&reader);
    Arena_Free(&arena);
}

TEST(monochrome_masks_read_most_significant_bits_first)
{
    uint8_t bytes[36] = {};
    M_Header(bytes, 0);
    bytes[32] = 0x81;
    bytes[33] = 0x3c;
    bytes[34] = 0xff;
    ARENA arena;
    Arena_Create(&arena, "BFNT test", 8192);
    BFNT sprites;
    const bool loaded = Result_Log(
        M_Load(bytes, sizeof(bytes), &arena, &sprites), LOG_LEVEL_ERROR);
    CHECK(loaded);
    if (loaded) {
        CHECK_EQ_INT(sprites.bits_per_pixel, 1);
        CHECK(!sprites.has_palette);
        const uint8_t expected[] = {
            1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1, 1, 1, 0, 0,
            1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
        };
        CHECK(memcmp(sprites.pixels, expected, sizeof(expected)) == 0);
    }
    Arena_Free(&arena);
}

TEST(rejects_every_truncated_prefix_in_all_three_modes)
{
    const uint8_t modes[] = { 0, 3, 0x83 };
    const size_t sizes[] = { 36, 48, 96 };
    ARENA arena;
    Arena_Create(&arena, "BFNT test", 8192);
    for (size_t mode = 0; mode < 3; mode++) {
        uint8_t bytes[96] = {};
        M_Header(bytes, modes[mode]);
        for (size_t size = 0; size < sizes[mode]; size++) {
            BFNT sprites;
            CHECK(!Result_Ignore(M_Load(bytes, size, &arena, &sprites)));
            CHECK(sprites.pixels == nullptr);
            CHECK_EQ_INT(sprites.count, 0);
            CHECK_EQ_INT(arena.used, 0);
        }
    }
    Arena_Free(&arena);
}

TEST(rejects_invalid_headers_without_asset_allocations)
{
    const size_t offsets[] = { 0, 5, 5, 5, 8, 8, 9, 10, 11, 12, 15, 28 };
    const uint8_t values[] = { 'X', 1, 0x80, 0xff, 0, 7, 8, 0, 1, 2, 2, 1 };
    ARENA arena;
    Arena_Create(&arena, "BFNT test", 8192);
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
        uint8_t bytes[96] = {};
        M_Header(bytes, 0x83);
        bytes[offsets[i]] = values[i];
        BFNT sprites;
        CHECK(!Result_Ignore(M_Load(bytes, sizeof(bytes), &arena, &sprites)));
        CHECK(sprites.pixels == nullptr);
        CHECK_EQ_INT(arena.used, 0);
    }
    Arena_Free(&arena);
}

TEST(supports_the_full_512_pattern_capacity)
{
    uint8_t bytes[32 + 512 * 4];
    M_Header(bytes, 3);
    bytes[10] = 1;
    bytes[14] = 0xff;
    bytes[15] = 1;
    memset(bytes + 32, 0xa5, sizeof(bytes) - 32);
    ARENA arena;
    Arena_Create(&arena, "BFNT test", 8192);
    BFNT sprites;
    const bool loaded = Result_Log(
        M_Load(bytes, sizeof(bytes), &arena, &sprites), LOG_LEVEL_ERROR);
    CHECK(loaded);
    if (loaded) {
        CHECK_EQ_INT(sprites.count, 512);
        CHECK_EQ_INT(sprites.pixels[4094], 10);
        CHECK_EQ_INT(sprites.pixels[4095], 5);
    }
    Arena_Free(&arena);
}

TEST(assets_share_an_arena_and_survive_reader_close)
{
    uint8_t bytes[96] = {};
    M_Header(bytes, 0x83);
    bytes[80] = 0x1f;
    bytes[88] = 0x23;
    ARENA arena;
    Arena_Create(&arena, "BFNT assets", 1024);
    BFNT first;
    BFNT second;
    CHECK(Result_Log(
        M_Load(bytes, sizeof(bytes), &arena, &first), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        M_Load(bytes, sizeof(bytes), &arena, &second), LOG_LEVEL_ERROR));
    memset(bytes, 0, sizeof(bytes));
    CHECK(first.pixels != second.pixels);
    CHECK_EQ_INT(first.pixels[1], 15);
    CHECK_EQ_INT(second.pixels[17], 3);
    CHECK_EQ_INT(arena.used, 64);
    Arena_Reset(&arena);
    CHECK_EQ_INT(arena.used, 0);
    Arena_Free(&arena);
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
    ARENA memory;
    Arena_Create(&memory, "BFNT test", 64 * 1024 * 1024);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    BFNT_PATTERN_BANK raw;
    CHECK(Result_Ignore(
        Bfnt_LoadPatterns(&reader, Arena_Allocator(&memory), 0, 0, &raw)));
    Reader_Close(&reader);
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    BFNT_PATTERN_BANK converted;
    CHECK(Result_Ignore(Bfnt_LoadPatterns(
        &reader, Arena_Allocator(&memory), 1, 2, &converted)));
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
    Arena_Free(&memory);
}

TEST(packed_patterns_convert_eight_by_eight_cels_into_tiny_packets)
{
    // Shaped like th05's STF01.BFT: eight 8 by 8 cels, all converted.
    uint8_t bytes[32 + 32 * 8];
    const size_t size = M_Bfnt(bytes, 8, 8, 8);
    for (size_t image = 0; image < 8; image++) {
        bytes[32 + image * 32] = (uint8_t)(0x12 + image);
        bytes[32 + image * 32 + 31] = 0x0f;
    }
    ARENA memory;
    Arena_Create(&memory, "BFNT test", 64 * 1024 * 1024);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    BFNT_PATTERN_BANK bank;
    CHECK(Result_Ignore(
        Bfnt_LoadPatterns(&reader, Arena_Allocator(&memory), 0, 8, &bank)));
    Reader_Close(&reader);
    CHECK_EQ_INT(bank.width, 8);
    CHECK_EQ_INT(bank.height, 8);
    CHECK_EQ_INT(bank.count, 8);
    for (size_t image = 0; image < 8; image++) {
        // One packet per color: 0x80, the color, then a byte per row.
        const uint8_t *const packet = bank.bytes + image * 40;
        const uint8_t colors[3] = { 1, (uint8_t)(image + 2), 15 };
        const uint8_t first_rows[3] = { 0x80, 0x40, 0 };
        const uint8_t last_rows[3] = { 0, 0, 0x01 };
        for (size_t i = 0; i < 3; i++) {
            CHECK_EQ_INT(packet[i * 10], 0x80);
            CHECK_EQ_INT(packet[i * 10 + 1], colors[i]);
            CHECK_EQ_INT(packet[i * 10 + 2], first_rows[i]);
            CHECK_EQ_INT(packet[i * 10 + 9], last_rows[i]);
        }
        CHECK_EQ_INT(packet[30], 0);
        CHECK_EQ_INT(packet[31], 0);
    }
    Arena_Free(&memory);
}

TEST(packed_patterns_empty_conversion_and_invalid_inputs)
{
    uint8_t bytes[32 + 128];
    size_t size = M_Bfnt(bytes, 16, 16, 1);
    ARENA memory;
    Arena_Create(&memory, "BFNT test", 64 * 1024 * 1024);
    READER reader;
    BFNT_PATTERN_BANK bank;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    CHECK(Result_Ignore(
        Bfnt_LoadPatterns(&reader, Arena_Allocator(&memory), 0, 1, &bank)));
    CHECK_EQ_INT(bank.bytes[0], 0);
    CHECK_EQ_INT(bank.bytes[1], 0);
    Reader_Close(&reader);
    for (size_t length = 0; length < size; length++) {
        Reader_OpenBuffer(&reader, bytes, length, nullptr);
        CHECK(!Result_Ignore(
            Bfnt_LoadPatterns(&reader, Arena_Allocator(&memory), 0, 1, &bank)));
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
        CHECK(!Result_Ignore(Bfnt_LoadPatterns(
            &reader, Arena_Allocator(&memory), ranges[i][0], ranges[i][1],
            &bank)));
        CHECK(bank.bytes == nullptr);
        Reader_Close(&reader);
    }
    size = M_Bfnt(bytes, 8, 2, 1);
    bytes[32] = 0x19;
    for (uint16_t converted = 0; converted < 2; converted++) {
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        CHECK_EQ_INT(
            Result_Ignore(Bfnt_LoadPatterns(
                &reader, Arena_Allocator(&memory), 0, converted, &bank)),
            converted == 0);
        if (converted == 0) {
            CHECK_EQ_INT(bank.bytes[0], 0xc0);
            CHECK_EQ_INT(bank.bytes[2], 0xc0);
            CHECK_EQ_INT(bank.bytes[8], 0x40);
        }
        Reader_Close(&reader);
    }
    bytes[5] = 0;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    CHECK(!Result_Ignore(
        Bfnt_LoadPatterns(&reader, Arena_Allocator(&memory), 0, 0, &bank)));
    Reader_Close(&reader);
    Arena_Free(&memory);
}

TEST(packed_patterns_retain_raw_palette_and_clear_on_failure)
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
    ARENA memory;
    Arena_Create(&memory, "BFNT test", 64 * 1024 * 1024);
    READER reader;
    BFNT_PATTERN_BANK bank;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    CHECK(Result_Ignore(
        Bfnt_LoadPatterns(&reader, Arena_Allocator(&memory), 0, 1, &bank)));
    Reader_Close(&reader);
    CHECK(bank.has_palette);
    CHECK_EQ_INT(bank.bytes[0], 0x80);
    memset(bytes, 255, sizeof(bytes));
    for (size_t color = 0; color < 16; color++) {
        CHECK_EQ_INT(bank.palette[color].red, 255 - color * 7);
        CHECK_EQ_INT(bank.palette[color].green, color * 13 + 2);
        CHECK_EQ_INT(bank.palette[color].blue, color * 9 + 1);
        CHECK_EQ_INT(bank.palette[color].alpha, color == 0 ? 0 : 255);
    }
    memset(bytes, 0, sizeof(bytes));
    M_Bfnt(bytes, 16, 16, 1);
    bytes[5] = 0x83;
    for (size_t size = 0; size < sizeof(bytes); size++) {
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        CHECK(!Result_Ignore(
            Bfnt_LoadPatterns(&reader, Arena_Allocator(&memory), 0, 0, &bank)));
        CHECK(!bank.has_palette);
        CHECK(bank.bytes == nullptr);
        CHECK_EQ_INT(bank.palette[15].green, 0);
        Reader_Close(&reader);
    }
    Arena_Free(&memory);
}

TEST(free_releases_loads_and_accepts_zeroed_values)
{
    uint8_t bytes[32 + 128 * 2];
    const size_t size = M_Bfnt(bytes, 16, 16, 2);
    TEST_ALLOCATOR owned;
    TestAllocator_Init(&owned);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    BFNT sprites;
    CHECK(Result_Log(
        Bfnt_Load(&reader, &owned.allocator, &sprites), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    BFNT_PATTERN_BANK bank;
    CHECK(Result_Log(
        Bfnt_LoadPatterns(&reader, &owned.allocator, 0, 0, &bank),
        LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    CHECK_EQ_INT(owned.live_blocks, 2);
    Bfnt_Free(&sprites);
    Bfnt_FreePatterns(&bank);
    CHECK_EQ_INT(owned.live_blocks, 0);
    CHECK_EQ_INT(owned.size_errors, 0);
    CHECK(sprites.pixels == nullptr && sprites.count == 0);
    CHECK(bank.bytes == nullptr && bank.count == 0);
    Bfnt_Free(&sprites);
    Bfnt_FreePatterns(&bank);
}
