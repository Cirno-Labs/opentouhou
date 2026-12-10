#include "tests/test.h"
#include "th05/assets/loaders/scripts.h"

#include "core/base/arena.h"
#include "core/base/cp932.h"
#include "core/base/utils.h"

static void M_Word(uint8_t *const bytes, const size_t at, const uint16_t value)
{
    bytes[at] = (uint8_t)value;
    bytes[at + 1] = (uint8_t)(value >> 8);
}

// The titles "A", "あ" and "" in CP932 come before th04's layout, which
// body indexes.
#define M_TITLES 6

static size_t M_Stage(uint8_t bytes[72])
{
    memset(bytes, 0, 72);
    M_Word(bytes, 0, 53 + M_TITLES);
    memcpy(&bytes[2], "A\0\x82\xa0\0\0", M_TITLES);
    uint8_t *const body = bytes + M_TITLES;
    body[2] = 5;
    body[8] = 6;
    for (size_t i = 0; i < 5; i++) {
        body[9 + i] = i + 1;
    }
    body[15] = 2;
    body[16] = 3;
    body[17] = 0x80;
    body[18] = 0x42;
    body[19] = 0xff;
    body[20] = 1;
    body[21] = 0xfe;
    body[22] = 0xaa;
    M_Word(body, 23, 7);
    body[25] = 2;
    body[26] = 0;
    M_Word(body, 27, 0x8000);
    M_Word(body, 29, 0x7fff);
    body[31] = 255;
    body[32] = 0xcc;
    body[33] = 0xdd;
    body[34] = 1;
    M_Word(body, 35, 0xffff);
    M_Word(body, 37, 16);
    body[39] = 3;
    M_Word(body, 42, 0xffff);
    body[44] = 1;
    body[45] = 1;
    return 55 + M_TITLES;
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
    uint8_t bytes[72];
    const size_t size = M_Stage(bytes);
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size + 1, nullptr);
    STAGE_SCRIPT stage;
    CHECK(Result_Ignore(
        Scripts_LoadStage(&reader, Arena_Allocator(&memory), &stage)));
    CHECK_EQ_INT(Reader_Remaining(&reader), 1);
    Reader_Close(&reader);
    memset(bytes, 0, sizeof(bytes));
    CHECK_EQ_STR(stage.stage_title, "A");
    CHECK_EQ_STR(stage.stage_song_title, "あ");
    CHECK_EQ_STR(stage.boss_song_title, "");
    CHECK_EQ_INT(stage.order_count, 5);
    CHECK_EQ_INT(stage.speed_count, 6);
    CHECK_EQ_INT(stage.speeds[4], 5);
    CHECK_EQ_INT(stage.script_count, 2);
    CHECK_EQ_INT(stage.scripts[0].size, 3);
    CHECK_EQ_INT(stage.scripts[0].bytes[1], 0x42);
    CHECK_EQ_INT(stage.scripts[0].offset, 21);
    CHECK_EQ_INT(stage.scripts[1].offset, 25);
    CHECK_EQ_INT(stage.wave_count, 2);
    CHECK_EQ_INT(stage.waves[0].frame, 7);
    CHECK_EQ_INT(stage.waves[0].offset, 27);
    CHECK_EQ_INT(stage.waves[0].spawn_count, 2);
    CHECK_EQ_INT(stage.waves[1].first_spawn, 2);
    CHECK_EQ_INT(stage.waves[1].frame, 65535);
    CHECK_EQ_INT(stage.spawns[0].x, -32768);
    CHECK_EQ_INT(stage.spawns[0].y, 32767);
    CHECK_EQ_INT(stage.spawns[0].item, 255);
    CHECK_EQ_INT(stage.spawns[0].subtype, 0xcc);
    CHECK_EQ_INT(stage.spawns[0].offset, 30);
    CHECK_EQ_INT(stage.spawns[1].x, -1);
    CHECK_EQ_INT(stage.terminator, 57);
    Arena_Free(&memory);
}

TEST(stage_invalid_ranges_and_every_truncated_prefix)
{
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    for (size_t size = 0; size < 55 + M_TITLES; size++) {
        for (size_t rewrite = 0; rewrite < 2; rewrite++) {
            uint8_t bytes[72];
            M_Stage(bytes);
            if (rewrite != 0 && size >= 2) {
                M_Word(bytes, 0, size - 2);
            }
            READER reader;
            Reader_OpenBuffer(&reader, bytes, size, nullptr);
            STAGE_SCRIPT stage;
            CHECK(!Result_Ignore(
                Scripts_LoadStage(&reader, Arena_Allocator(&memory), &stage)));
            CHECK(stage.storage == nullptr);
            Reader_Close(&reader);
        }
    }
    const size_t offsets[] = { 2, 8, 14, 20, 21, 22, 31, 32 };
    const uint8_t values[] = { 0x81, 4, 5, 1, 33, 0, 0, 2 };
    for (size_t i = 0; i < sizeof(offsets) / sizeof(*offsets); i++) {
        uint8_t bytes[72];
        const size_t size = M_Stage(bytes);
        bytes[offsets[i]] = values[i];
        READER reader;
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        STAGE_SCRIPT stage;
        CHECK(!Result_Ignore(
            Scripts_LoadStage(&reader, Arena_Allocator(&memory), &stage)));
        Reader_Close(&reader);
    }
    Arena_Free(&memory);
}

TEST(empty_schedule_and_opaque_wave_marker)
{
    const uint8_t markers[] = { 0, 0xff, 0xaa };
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    for (size_t i = 0; i < sizeof(markers); i++) {
        uint8_t bytes[72];
        M_Stage(bytes);
        bytes[22 + M_TITLES] = markers[i];
        M_Word(bytes, 23 + M_TITLES, 0);
        M_Word(bytes, 0, 23 + M_TITLES);
        READER reader;
        Reader_OpenBuffer(&reader, bytes, 25 + M_TITLES, nullptr);
        STAGE_SCRIPT stage;
        CHECK(Result_Ignore(
            Scripts_LoadStage(&reader, Arena_Allocator(&memory), &stage)));
        CHECK_EQ_INT(stage.wave_count, 0);
        CHECK(stage.waves == nullptr);
        CHECK(stage.spawns == nullptr);
        CHECK_EQ_INT(stage.terminator, 27);
        Reader_Close(&reader);
    }
    Arena_Free(&memory);
}

TEST(map_visible_addresses_and_cross_validation)
{
    uint8_t bytes[648];
    M_Map(bytes);
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    STAGE_MAP map;
    CHECK(Result_Ignore(
        Scripts_LoadMap(&reader, Arena_Allocator(&memory), &map)));
    Reader_Close(&reader);
    memset(bytes, 0, sizeof(bytes));
    CHECK_EQ_INT(map.count, 2);
    CHECK_EQ_INT(map.required_tile_count, 100);
    CHECK_EQ_INT(map.sections[0].tiles[0][0], 0);
    CHECK_EQ_INT(map.sections[0].tiles[1][1], 25);
    CHECK_EQ_INT(map.sections[1].tiles[0][0], 20);
    uint8_t stage_bytes[72];
    const size_t size = M_Stage(stage_bytes);
    stage_bytes[3 + M_TITLES] = 2;
    Reader_OpenBuffer(&reader, stage_bytes, size, nullptr);
    STAGE_SCRIPT stage;
    CHECK(Result_Ignore(
        Scripts_LoadStage(&reader, Arena_Allocator(&memory), &stage)));
    Reader_Close(&reader);
    CHECK(Result_Ignore(Scripts_ValidateStage(&stage, &map)));
    map.count = 1;
    CHECK(!Result_Ignore(Scripts_ValidateStage(&stage, &map)));
    map.count = 2;
    stage_bytes[3 + M_TITLES] = 1;
    Reader_OpenBuffer(&reader, stage_bytes, size, nullptr);
    CHECK(Result_Ignore(
        Scripts_LoadStage(&reader, Arena_Allocator(&memory), &stage)));
    Reader_Close(&reader);
    CHECK(!Result_Ignore(Scripts_ValidateStage(&stage, &map)));
    Arena_Free(&memory);
}

TEST(map_invalid_extents_addresses_and_padding)
{
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    uint8_t bytes[648];
    M_Map(bytes);
    for (size_t size = 0; size < sizeof(bytes); size++) {
        READER reader;
        Reader_OpenBuffer(&reader, bytes, size, nullptr);
        STAGE_MAP map;
        CHECK(!Result_Ignore(
            Scripts_LoadMap(&reader, Arena_Allocator(&memory), &map)));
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
        CHECK(!Result_Ignore(
            Scripts_LoadMap(&reader, Arena_Allocator(&memory), &map)));
        Reader_Close(&reader);
    }
    M_Map(bytes);
    M_Word(bytes, 8 + 48, 0xffff);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    STAGE_MAP map;
    CHECK(Result_Ignore(
        Scripts_LoadMap(&reader, Arena_Allocator(&memory), &map)));
    Reader_Close(&reader);
    Arena_Free(&memory);
}

TEST(demo_banks_extent_and_ownership)
{
    uint8_t *const bytes = Mem_AllocZ(40001);
    bytes[0] = 0x31;
    bytes[4999] = 0x42;
    bytes[5000] = 1;
    bytes[9999] = 3;
    bytes[20000] = 4;
    bytes[39999] = 5;
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    const size_t sizes[] = { 0, 8000, 9999, 10000, 10001, 39999, 40000, 40001 };
    for (size_t i = 0; i < ARRAY_SIZE(sizes); i++) {
        const bool valid = sizes[i] == 10000 || sizes[i] == 40000;
        READER reader;
        Reader_OpenBuffer(&reader, bytes, sizes[i], nullptr);
        DEMO_DATA demo;
        CHECK_EQ_INT(
            Result_Ignore(
                Scripts_LoadDemo(&reader, Arena_Allocator(&memory), &demo)),
            valid);
        Reader_Close(&reader);
        if (valid) {
            CHECK_EQ_INT(demo.frame_count, sizes[i] / 2);
            CHECK_EQ_INT(demo.actions[0], 0x31);
            CHECK_EQ_INT(demo.focus[0], sizes[i] == 10000 ? 1 : 4);
            CHECK_EQ_INT(
                demo.focus[demo.frame_count - 1], sizes[i] == 10000 ? 3 : 5);
        } else {
            CHECK(demo.actions == nullptr);
        }
    }
    Arena_Free(&memory);
    Mem_Free(bytes);
}

TEST(script_text_encoding_commands_and_failures)
{
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    char *bytes;
    const char *const text = "\\n0霊夢。\\p01,\\wait 2\r\n";
    CHECK(Result_Ignore(Cp932_Encode(text, strlen(text), &bytes)));
    READER reader;
    Reader_OpenBuffer(&reader, bytes, strlen(bytes), nullptr);
    SCRIPT_TEXT script;
    CHECK(Result_Ignore(
        Scripts_LoadText(&reader, Arena_Allocator(&memory), &script)));
    Reader_Close(&reader);
    Mem_Free(bytes);
    CHECK_EQ_STR(script.text, text);
    CHECK_EQ_INT(script.size, strlen(text));
    Scripts_FreeText(&script, Arena_Allocator(&memory));
    const uint8_t invalid[][3] = { { 'a', 0, 'b' }, { 0x81, 0x7f, 'a' } };
    for (size_t i = 0; i < 2; i++) {
        Reader_OpenBuffer(&reader, invalid[i], 3, nullptr);
        CHECK(!Result_Ignore(
            Scripts_LoadText(&reader, Arena_Allocator(&memory), &script)));
        CHECK(script.text == nullptr);
        Reader_Close(&reader);
    }
    uint8_t *const large = Mem_AllocZ(65536);
    Reader_OpenBuffer(&reader, large, 65536, nullptr);
    CHECK(!Result_Ignore(
        Scripts_LoadText(&reader, Arena_Allocator(&memory), &script)));
    Reader_Close(&reader);
    Mem_Free(large);
    Reader_OpenBuffer(&reader, nullptr, 0, nullptr);
    CHECK(Result_Ignore(
        Scripts_LoadText(&reader, Arena_Allocator(&memory), &script)));
    CHECK_EQ_STR(script.text, "");
    Scripts_FreeText(&script, Arena_Allocator(&memory));
    Reader_Close(&reader);
    Arena_Free(&memory);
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

TEST(demo_io_failure_leaves_the_bank_empty)
{
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    READER reader;
    bool closed = false;
    Reader_OpenSource(&reader, &m_FailingSource, &closed, 10000, nullptr);
    DEMO_DATA demo;
    CHECK(!Result_Ignore(
        Scripts_LoadDemo(&reader, Arena_Allocator(&memory), &demo)));
    CHECK(demo.actions == nullptr);
    CHECK(demo.focus == nullptr);
    Reader_Close(&reader);
    CHECK(closed);
    Arena_Free(&memory);
}

TEST(dialogue_commands_sections_and_failures)
{
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 1024 * 1024);
    // Reimu's script: side, face, a box with a gaiji, a character, a
    // nested box begin and a line, its key; an ignored byte; a sprite, a
    // load, the end of the first call, then music and the second end.
    uint8_t bytes[64] = {};
    const uint8_t script[] = {
        0x00, 0x02, 0x03, 0x0d, 0x0c, 0x09, 0x88, 0x9f, 0x0d, 0x0b, 0xff,
        0x42, 0x06, 0xc0, 0x00, 0x30, 0x00, 0xb4, 0x03, 's',  't',  '0',
        '0',  '.',  'b',  'b',  '1',  0x00, 0xff, 0x05, '$',  0x00, 0xff,
    };
    M_Word(bytes, 0, 10);
    M_Word(bytes, 2, (uint16_t)(10 + sizeof(script)));
    M_Word(bytes, 4, (uint16_t)(10 + sizeof(script)));
    M_Word(bytes, 6, (uint16_t)(10 + sizeof(script)));
    M_Word(bytes, 8, (uint16_t)(10 + sizeof(script)));
    memcpy(bytes + 10, script, sizeof(script));
    const size_t size = 10 + sizeof(script);
    SCRIPT_COMMAND *commands = nullptr;
    int32_t count = 0;
    CHECK(Result_Ignore(Scripts_LoadDialogue(
        bytes, size, 0, Arena_Allocator(&memory), &commands, &count)));
    const DIALOGUE_COMMAND_KIND kinds[] = {
        DIALOGUE_SIDE_PLAYER,   DIALOGUE_FACE, DIALOGUE_BOX,   DIALOGUE_GAIJI,
        DIALOGUE_TEXT,          DIALOGUE_LINE, DIALOGUE_KEY,   DIALOGUE_SPRITE,
        DIALOGUE_LOAD_PATTERNS, DIALOGUE_STOP, DIALOGUE_MUSIC, DIALOGUE_STOP,
    };
    CHECK_EQ_INT(count, (int32_t)ARRAY_SIZE(kinds));
    for (size_t i = 0; i < ARRAY_SIZE(kinds); i++) {
        CHECK_EQ_INT(commands[i].kind, kinds[i]);
    }
    CHECK_EQ_INT(commands[1].value, 3);
    CHECK_EQ_INT(commands[3].value, 9);
    CHECK_EQ_INT(commands[4].text[0], 0x88);
    CHECK_EQ_INT(commands[4].text[1], 0x9f);
    CHECK_EQ_INT(commands[7].left, 192);
    CHECK_EQ_INT(commands[7].top, 48);
    CHECK_EQ_INT(commands[7].value, 180);
    CHECK_EQ_STR(commands[8].name, "st00.bb1");
    CHECK_EQ_STR(commands[10].name, "$");
    // Other characters' scripts are empty here.
    CHECK(Result_Ignore(Scripts_LoadDialogue(
        bytes, size, 3, Arena_Allocator(&memory), &commands, &count)));
    CHECK_EQ_INT(count, 0);
    // A face command inside a box, an open box at the end, a cut name and
    // a range past the file fail.
    uint8_t bad[16] = {};
    M_Word(bad, 0, 10);
    M_Word(bad, 2, 13);
    bad[10] = 0x0d;
    bad[11] = 0x02;
    bad[12] = 0x00;
    CHECK(!Result_Ignore(Scripts_LoadDialogue(
        bad, sizeof(bad), 0, Arena_Allocator(&memory), &commands, &count)));
    CHECK(commands == nullptr);
    M_Word(bad, 2, 11);
    CHECK(!Result_Ignore(Scripts_LoadDialogue(
        bad, sizeof(bad), 0, Arena_Allocator(&memory), &commands, &count)));
    bad[10] = 0x03;
    bad[11] = 'a';
    M_Word(bad, 2, 12);
    CHECK(!Result_Ignore(Scripts_LoadDialogue(
        bad, sizeof(bad), 0, Arena_Allocator(&memory), &commands, &count)));
    M_Word(bad, 2, 17);
    CHECK(!Result_Ignore(Scripts_LoadDialogue(
        bad, sizeof(bad), 0, Arena_Allocator(&memory), &commands, &count)));
    Arena_Free(&memory);
}
