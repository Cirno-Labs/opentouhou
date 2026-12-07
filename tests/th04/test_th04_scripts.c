#include "tests/test.h"
#include "tests/test_allocator.h"
#include "th04/assets/loaders/scripts.h"

#include "core/base/cp932.h"

static void M_Word(uint8_t *const bytes, const size_t at, const uint16_t value)
{
    bytes[at] = (uint8_t)value;
    bytes[at + 1] = (uint8_t)(value >> 8);
}

static size_t M_Stage(uint8_t bytes[64])
{
    memset(bytes, 0, 64);
    M_Word(bytes, 0, 53);
    bytes[2] = 5;
    bytes[8] = 6;
    for (size_t i = 0; i < 5; i++) {
        bytes[9 + i] = i + 1;
    }
    bytes[15] = 2;
    bytes[16] = 3;
    bytes[17] = 0x80;
    bytes[18] = 0x42;
    bytes[19] = 0xff;
    bytes[20] = 1;
    bytes[21] = 0xfe;
    bytes[22] = 0xaa;
    M_Word(bytes, 23, 7);
    bytes[25] = 2;
    bytes[26] = 0;
    M_Word(bytes, 27, 0x8000);
    M_Word(bytes, 29, 0x7fff);
    bytes[31] = 255;
    bytes[32] = 0xcc;
    bytes[33] = 0xdd;
    bytes[34] = 1;
    M_Word(bytes, 35, 0xffff);
    M_Word(bytes, 37, 16);
    bytes[39] = 3;
    M_Word(bytes, 42, 0xffff);
    bytes[44] = 1;
    bytes[45] = 1;
    return 55;
}

static void M_Map(uint8_t bytes[648])
{
    memset(bytes, 0, 648);
    M_Word(bytes, 0, 640);
    for (size_t section = 0; section < 2; section++) {
        for (size_t row = 0; row < 5; row++) {
            for (size_t column = 0; column < 24; column++) {
                const size_t tile = (section * 120 + row * 24 + column) % 100;
                M_Word(
                    bytes, 8 + section * 320 + row * 64 + column * 2,
                    72 + 2 * (tile / 25) + 1280 * (tile % 25));
            }
        }
    }
}

TEST(stage_spans_offsets_and_signed_spawns)
{
    uint8_t bytes[64];
    const size_t size = M_Stage(bytes);
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size + 1, nullptr);
    STAGE_SCRIPT stage;
    CHECK(Result_Ignore(Scripts_LoadStage(&reader, &memory.allocator, &stage)));
    CHECK_EQ_INT(Reader_Remaining(&reader), 1);
    Reader_Close(&reader);
    memset(bytes, 0, sizeof(bytes));
    CHECK_EQ_INT(stage.order_count, 5);
    CHECK_EQ_INT(stage.speed_count, 6);
    CHECK_EQ_INT(stage.speeds[4], 5);
    CHECK_EQ_INT(stage.script_count, 2);
    CHECK_EQ_INT(stage.scripts[0].size, 3);
    CHECK_EQ_INT(stage.scripts[0].bytes[1], 0x42);
    CHECK_EQ_INT(stage.scripts[0].offset, 14);
    CHECK_EQ_INT(stage.scripts[1].offset, 18);
    CHECK_EQ_INT(stage.wave_count, 2);
    CHECK_EQ_INT(stage.waves[0].frame, 7);
    CHECK_EQ_INT(stage.waves[0].offset, 20);
    CHECK_EQ_INT(stage.waves[0].spawn_count, 2);
    CHECK_EQ_INT(stage.waves[1].first_spawn, 2);
    CHECK_EQ_INT(stage.waves[1].frame, 65535);
    CHECK_EQ_INT(stage.spawns[0].x, -32768);
    CHECK_EQ_INT(stage.spawns[0].y, 32767);
    CHECK_EQ_INT(stage.spawns[0].item, 255);
    CHECK_EQ_INT(stage.spawns[0].offset, 23);
    CHECK_EQ_INT(stage.spawns[1].x, -1);
    CHECK_EQ_INT(stage.terminator, 50);
    Scripts_FreeStage(&stage, &memory.allocator);
    Scripts_FreeStage(&stage, &memory.allocator);
    CHECK_EQ_INT(memory.live_bytes, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
}

TEST(stage_invalid_ranges_and_every_truncated_prefix)
{
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    for (size_t size = 0; size < 55; size++) {
        for (size_t rewrite = 0; rewrite < 2; rewrite++) {
            uint8_t bytes[64];
            M_Stage(bytes);
            if (rewrite != 0 && size >= 2) {
                M_Word(bytes, 0, size - 2);
            }
            READER reader;
            Reader_OpenBuffer(&reader, bytes, size, nullptr);
            STAGE_SCRIPT stage;
            CHECK(!Result_Ignore(
                Scripts_LoadStage(&reader, &memory.allocator, &stage)));
            CHECK(stage.storage == nullptr);
            CHECK_EQ_INT(memory.live_blocks, 0);
            Reader_Close(&reader);
        }
    }
    const size_t offsets[] = { 2, 8, 14, 15, 16, 25, 26 };
    const uint8_t values[] = { 4, 5, 1, 33, 0, 0, 2 };
    for (size_t i = 0; i < sizeof(offsets) / sizeof(*offsets); i++) {
        uint8_t bytes[64];
        const size_t size = M_Stage(bytes);
        bytes[offsets[i]] = values[i];
        READER reader;
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        STAGE_SCRIPT stage;
        CHECK(!Result_Ignore(
            Scripts_LoadStage(&reader, &memory.allocator, &stage)));
        CHECK_EQ_INT(memory.live_blocks, 0);
        Reader_Close(&reader);
    }
}

TEST(empty_schedule_and_opaque_wave_marker)
{
    const uint8_t markers[] = { 0, 0xff, 0xaa };
    for (size_t i = 0; i < sizeof(markers); i++) {
        uint8_t bytes[64];
        M_Stage(bytes);
        bytes[22] = markers[i];
        M_Word(bytes, 23, 0);
        M_Word(bytes, 0, 23);
        READER reader;
        Reader_OpenBuffer(&reader, bytes, 25, nullptr);
        STAGE_SCRIPT stage;
        CHECK(Result_Ignore(
            Scripts_LoadStage(&reader, &g_HeapAllocator, &stage)));
        CHECK_EQ_INT(stage.wave_count, 0);
        CHECK(stage.waves == nullptr);
        CHECK(stage.spawns == nullptr);
        CHECK_EQ_INT(stage.terminator, 20);
        Scripts_FreeStage(&stage, &g_HeapAllocator);
        Reader_Close(&reader);
    }
}

TEST(map_visible_addresses_and_cross_validation)
{
    uint8_t bytes[648];
    M_Map(bytes);
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    STAGE_MAP map;
    CHECK(Result_Ignore(Scripts_LoadMap(&reader, &memory.allocator, &map)));
    Reader_Close(&reader);
    memset(bytes, 0, sizeof(bytes));
    CHECK_EQ_INT(map.count, 2);
    CHECK_EQ_INT(map.required_tile_count, 100);
    CHECK_EQ_INT(map.sections[0].tiles[0][0], 0);
    CHECK_EQ_INT(map.sections[0].tiles[1][1], 25);
    CHECK_EQ_INT(map.sections[1].tiles[0][0], 20);
    uint8_t stage_bytes[64];
    const size_t size = M_Stage(stage_bytes);
    stage_bytes[3] = 1;
    Reader_OpenBuffer(&reader, stage_bytes, size, nullptr);
    STAGE_SCRIPT stage;
    CHECK(Result_Ignore(Scripts_LoadStage(&reader, &memory.allocator, &stage)));
    Reader_Close(&reader);
    CHECK(Result_Ignore(Scripts_ValidateStage(&stage, &map)));
    map.count = 1;
    CHECK(!Result_Ignore(Scripts_ValidateStage(&stage, &map)));
    map.count = 2;
    Scripts_FreeMap(&map, &memory.allocator);
    Scripts_FreeStage(&stage, &memory.allocator);
    CHECK_EQ_INT(memory.live_blocks, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
}

TEST(map_invalid_extents_addresses_and_padding)
{
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    uint8_t bytes[648];
    M_Map(bytes);
    for (size_t size = 0; size < sizeof(bytes); size++) {
        READER reader;
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        STAGE_MAP map;
        CHECK(
            !Result_Ignore(Scripts_LoadMap(&reader, &memory.allocator, &map)));
        CHECK(map.sections == nullptr);
        Reader_Close(&reader);
    }
    const uint16_t addresses[] = { 0, 71, 73, 80, 72 + 25 * 1280 };
    for (size_t i = 0; i < sizeof(addresses) / sizeof(*addresses); i++) {
        M_Map(bytes);
        M_Word(bytes, 8, addresses[i]);
        READER reader;
        Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
        STAGE_MAP map;
        CHECK(
            !Result_Ignore(Scripts_LoadMap(&reader, &memory.allocator, &map)));
        Reader_Close(&reader);
    }
    M_Map(bytes);
    M_Word(bytes, 8 + 48, 0xffff);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    STAGE_MAP map;
    CHECK(Result_Ignore(Scripts_LoadMap(&reader, &memory.allocator, &map)));
    Scripts_FreeMap(&map, &memory.allocator);
    Reader_Close(&reader);
    CHECK_EQ_INT(memory.live_bytes, 0);
}

TEST(demo_banks_extent_and_ownership)
{
    uint8_t bytes[8001] = {};
    bytes[0] = 0x31;
    bytes[3999] = 0x42;
    bytes[4000] = 1;
    bytes[7999] = 3;
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    const size_t sizes[] = { 0, 7999, 8000, 8001 };
    for (size_t i = 0; i < 4; i++) {
        READER reader;
        Reader_OpenBuffer(&reader, bytes, sizes[i], nullptr);
        DEMO_DATA demo;
        CHECK_EQ_INT(
            Result_Ignore(Scripts_LoadDemo(&reader, &memory.allocator, &demo)),
            sizes[i] == 8000);
        Reader_Close(&reader);
        if (sizes[i] == 8000) {
            CHECK_EQ_INT(demo.actions[3999], 0x42);
            CHECK_EQ_INT(demo.focus[0], 1);
            CHECK_EQ_INT(demo.focus[3999], 3);
            Scripts_FreeDemo(&demo, &memory.allocator);
            Scripts_FreeDemo(&demo, &memory.allocator);
        }
        CHECK_EQ_INT(memory.live_blocks, 0);
    }
    CHECK_EQ_INT(memory.size_errors, 0);
}

TEST(script_text_encoding_commands_and_failures)
{
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    char *bytes;
    const char *const text = "\\n0霊夢。\\p01,\\wait 2\r\n";
    CHECK(Result_Ignore(Cp932_Encode(text, strlen(text), &bytes)));
    READER reader;
    Reader_OpenBuffer(&reader, bytes, strlen(bytes), nullptr);
    SCRIPT_TEXT script;
    CHECK(Result_Ignore(Scripts_LoadText(&reader, &memory.allocator, &script)));
    Reader_Close(&reader);
    Mem_Free(bytes);
    CHECK_EQ_STR(script.text, text);
    CHECK_EQ_INT(script.size, strlen(text));
    Scripts_FreeText(&script, &memory.allocator);
    const uint8_t invalid[][3] = { { 'a', 0, 'b' }, { 0x81, 0x7f, 'a' } };
    for (size_t i = 0; i < 2; i++) {
        Reader_OpenBuffer(&reader, invalid[i], 3, nullptr);
        CHECK(!Result_Ignore(
            Scripts_LoadText(&reader, &memory.allocator, &script)));
        CHECK(script.text == nullptr);
        Reader_Close(&reader);
    }
    uint8_t *const large = Mem_AllocZ(65536);
    Reader_OpenBuffer(&reader, large, 65536, nullptr);
    CHECK(
        !Result_Ignore(Scripts_LoadText(&reader, &memory.allocator, &script)));
    Reader_Close(&reader);
    Mem_Free(large);
    Reader_OpenBuffer(&reader, nullptr, 0, nullptr);
    CHECK(Result_Ignore(Scripts_LoadText(&reader, &memory.allocator, &script)));
    CHECK_EQ_STR(script.text, "");
    Scripts_FreeText(&script, &memory.allocator);
    Reader_Close(&reader);
    CHECK_EQ_INT(memory.live_bytes, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
}

static RESULT M_ReadFailure(
    void *const user, const size_t offset, void *const out, const size_t size)
{
    return FAIL("Injected read failure");
}

static void M_CloseFailureSource(void *const user)
{
    *(bool *)user = true;
}

static const READER_SOURCE_FUNCS m_FailingSource = {
    .read_at = M_ReadFailure,
    .close = M_CloseFailureSource,
};

TEST(demo_io_failure_releases_the_allocated_bank)
{
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    READER reader;
    bool closed = false;
    Reader_OpenSource(&reader, &m_FailingSource, &closed, 8000, nullptr);
    DEMO_DATA demo;
    CHECK(!Result_Ignore(Scripts_LoadDemo(&reader, &memory.allocator, &demo)));
    CHECK(demo.actions == nullptr);
    CHECK(demo.focus == nullptr);
    CHECK_EQ_INT(memory.live_bytes, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
    Reader_Close(&reader);
    CHECK(closed);
}
