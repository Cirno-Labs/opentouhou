#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_data.h"
#include "tests/th08/th08_ecl_builder.h"
#include "th08/data.h"
#include "th08/enemy/ecl/file.h"
#include "th08/saves.h"
#include "th08/session.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/host/null.h"

#include <stdlib.h>
#include <string.h>

#define M_ALL 0xff
#define M_PATH "ecldata1.ecl"

// Appends an instruction for all difficulties with the argument words
// that follow mask.
#define M_INSTR(sub_, time_, opcode_, mask_, ...)                              \
    EclBuilder_Instr(                                                          \
        &m_Builder, sub_, time_, opcode_, M_ALL, mask_,                        \
        (const uint32_t[]) { __VA_ARGS__ },                                    \
        (int32_t)(sizeof((const uint32_t[]) { __VA_ARGS__ }) / 4))
#define M_NOARGS(sub_, time_, opcode_)                                         \
    EclBuilder_Instr(&m_Builder, sub_, time_, opcode_, M_ALL, 0, nullptr, 0)
#define M_F(x_) EclBuilder_Float(x_)
#define M_NONE ((uint32_t)-1)

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };

static char *m_Directory;
static ECL_BUILDER m_Builder;
static uint8_t m_File[ECL_BUILDER_MAX_SIZE];

static void M_SetUp(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    Session_Reset();
    Session_SetStage(STAGE_1);
    EclBuilder_Init(&m_Builder);
}

static void M_TearDown(void)
{
    EnemyEcl_Free();
    Th08Data_Unmount();
    Mem_Free(m_Directory);
}

// Writes size bytes of m_File as the script file path and loads the
// session's file.
static bool M_LoadBytesAs(const char *const path, const size_t size)
{
    Th08Data_WriteFile(m_Directory, path, m_File, size);
    Th08Data_Unmount();
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    return Result_Log(EnemyEcl_Load(), LOG_LEVEL_INFO);
}

static bool M_LoadBytes(const size_t size)
{
    return M_LoadBytesAs(M_PATH, size);
}

static size_t M_Build(void)
{
    return EclBuilder_Build(&m_Builder, m_File);
}

static bool M_Loads(void)
{
    return M_LoadBytes(M_Build());
}

static void M_PutU32(const size_t offset, const uint32_t value)
{
    memcpy(&m_File[offset], &value, 4);
}

TEST(load_reads_subroutines_and_timelines)
{
    M_SetUp("load");
    const int32_t sub = EclBuilder_BeginSub(&m_Builder);
    M_INSTR(sub, 0, ECL_OP_SET_INT, 0x1, 10000, 7);
    EclBuilder_Instr(
        &m_Builder, sub, 3, ECL_OP_WAIT, 0x06, 0, (const uint32_t[]) { 2 }, 1);
    const int32_t timeline = EclBuilder_BeginTimeline(&m_Builder);
    const uint32_t spawn[7] = { 0, M_F(16.0f), M_F(32.0f), 50, 3, 900 };
    EclBuilder_Entry(
        &m_Builder, timeline, 5, ECL_TIMELINE_SPAWN_MIRRORED, 0x0c, 32, spawn);
    const uint32_t random[7] = {
        0, M_F(8.0f), M_F(96.0f), M_F(-4.0f), 1, 2, 3,
    };
    EclBuilder_Entry(
        &m_Builder, timeline, 6, ECL_TIMELINE_SPAWN_RANDOM, M_ALL, 36, random);
    const uint32_t anywhere[7] = { 0, M_F(12.0f), 4, 5, 6 };
    EclBuilder_Entry(
        &m_Builder, timeline, 7, ECL_TIMELINE_SPAWN_ANYWHERE_MIRRORED, M_ALL,
        28, anywhere);
    const uint32_t items[7] = { 0, M_F(1.0f), M_F(2.0f), 40, 8, 9, 100 };
    EclBuilder_Entry(
        &m_Builder, timeline, 8, ECL_TIMELINE_SPAWN_ITEMS, M_ALL, 36, items);
    const uint32_t boss[7] = { 1, 4 };
    EclBuilder_Entry(
        &m_Builder, timeline, 9, ECL_TIMELINE_INTERRUPT_BOSS, M_ALL, 16, boss);
    CHECK(M_Loads());

    CHECK(EnemyEcl_IsSub(0));
    CHECK(!EnemyEcl_IsSub(1));
    CHECK(!EnemyEcl_IsSub(-1));
    const ECL_INSTR *const set = EnemyEcl_GetInstr(0, 0);
    CHECK_EQ_INT(set->opcode, ECL_OP_SET_INT);
    CHECK_EQ_INT(set->param_mask, 0x1);
    CHECK_EQ_INT(set->args[1].i, 7);
    const ECL_INSTR *const wait = EnemyEcl_GetInstr(0, 1);
    CHECK_EQ_INT(wait->time, 3);
    CHECK_EQ_INT(wait->difficulty_mask, 0x06);
    CHECK_EQ_INT(EnemyEcl_GetInstr(0, 2)->time, -1);

    CHECK_EQ_INT(EnemyEcl_GetTimelineCount(), 1);
    const ECL_TIMELINE_ENTRY *const entries = EnemyEcl_GetTimeline(0);
    CHECK_EQ_INT(entries[0].time, 5);
    CHECK_EQ_INT(entries[0].difficulty_mask, 0x0c);
    CHECK(entries[0].args.spawn.pos.x == 16.0f);
    CHECK(entries[0].args.spawn.pos.y == 32.0f);
    CHECK_EQ_INT(entries[0].args.spawn.life, 50);
    CHECK_EQ_INT(entries[0].args.spawn.item, 3);
    CHECK_EQ_INT(entries[0].args.spawn.score, 900);
    CHECK(entries[1].args.spawn.pos.x == 8.0f);
    CHECK(entries[1].args.spawn.x_max == 96.0f);
    CHECK(entries[1].args.spawn.pos.y == -4.0f);
    CHECK_EQ_INT(entries[1].args.spawn.score, 3);
    CHECK(entries[2].args.spawn.pos.y == 12.0f);
    CHECK_EQ_INT(entries[2].args.spawn.life, 4);
    CHECK_EQ_INT(entries[2].args.spawn.score, 6);
    CHECK_EQ_INT(entries[3].args.spawn.item, -1);
    CHECK_EQ_INT(entries[3].args.spawn.point_items, 8);
    CHECK_EQ_INT(entries[3].args.spawn.power_items, 9);
    CHECK_EQ_INT(entries[3].args.spawn.score, 100);
    CHECK_EQ_INT(entries[4].args.other.arg, 1);
    CHECK_EQ_INT(entries[4].args.other.interrupt, 4);
    CHECK(entries[5].time < 0);
    M_TearDown();
}

TEST(load_reads_only_the_bytes_an_entry_has)
{
    M_SetUp("short_entry");
    EclBuilder_BeginSub(&m_Builder);
    const int32_t timeline = EclBuilder_BeginTimeline(&m_Builder);
    const uint32_t spawn[7] = { 0, M_F(16.0f), M_F(32.0f), 50, 3, 900 };
    EclBuilder_Entry(
        &m_Builder, timeline, 1, ECL_TIMELINE_SPAWN, M_ALL, 20, spawn);
    CHECK(M_Loads());
    const ECL_TIMELINE_ENTRY *const entry = EnemyEcl_GetTimeline(0);
    CHECK(entry->args.spawn.pos.y == 32.0f);
    CHECK_EQ_INT(entry->args.spawn.life, 0);
    CHECK_EQ_INT(entry->args.spawn.score, 0);
    M_TearDown();
}

TEST(load_rejects_a_bad_header)
{
    M_SetUp("bad_header");
    EclBuilder_BeginSub(&m_Builder);
    size_t size = M_Build();
    M_PutU32(0, 0x700);
    CHECK(!M_LoadBytes(size));
    CHECK(!M_LoadBytes(6));
    size = M_Build();
    m_File[6] = 17;
    CHECK(!M_LoadBytes(size));
    size = M_Build();
    M_PutU32(ECL_BUILDER_SUB_TABLE, 0x10000);
    CHECK(!M_LoadBytes(size));
    size = M_Build();
    CHECK(M_LoadBytes(size));
    M_TearDown();
}

TEST(load_rejects_an_instruction_past_the_file_or_too_short)
{
    M_SetUp("bad_instr");
    const int32_t sub = EclBuilder_BeginSub(&m_Builder);
    M_INSTR(sub, 0, ECL_OP_SET_INT, 0, 10000, 1);
    const size_t size = M_Build();
    CHECK(!M_LoadBytes(size - 16));
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(sub, 0, ECL_OP_SET_INT, 0, 10000);
    CHECK(!M_Loads());
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(sub, 0, ECL_OP_FIRE_FAN, 0, 0, 1, 1, 0, 0, 0, 0);
    CHECK(!M_Loads());
    M_TearDown();
}

TEST(load_rejects_an_opcode_the_game_does_not_have)
{
    M_SetUp("bad_opcode");
    const int32_t sub = EclBuilder_BeginSub(&m_Builder);
    M_NOARGS(sub, 0, 3);
    M_NOARGS(sub, 0, 84);
    M_NOARGS(sub, 0, 85);
    CHECK(M_Loads());
    M_NOARGS(sub, 0, ECL_OP_COUNT);
    CHECK(!M_Loads());
    M_TearDown();
}

TEST(load_rejects_a_jump_between_instructions)
{
    M_SetUp("bad_jump");
    const int32_t sub = EclBuilder_BeginSub(&m_Builder);
    M_NOARGS(sub, 0, ECL_OP_NOP);
    const int32_t jump = M_INSTR(sub, 1, ECL_OP_JUMP, 0, 0, (uint32_t)-12);
    const int32_t loop = M_INSTR(sub, 2, ECL_OP_LOOP, 0, 0, (uint32_t)-32, 3);
    const int32_t branch =
        M_INSTR(sub, 3, ECL_OP_JUMP_LESS_FLOAT, 0, M_F(1.0f), M_F(2.0f), 0, 40);
    M_NOARGS(sub, 4, ECL_OP_NOP);
    CHECK(M_Loads());
    CHECK_EQ_INT(EnemyEcl_GetInstr(0, 1)->target, 0);
    CHECK_EQ_INT(EnemyEcl_GetInstr(0, 2)->target, 0);
    CHECK_EQ_INT(EnemyEcl_GetInstr(0, 3)->target, 5);

    EclBuilder_SetArg(&m_Builder, sub, jump, 1, (uint32_t)-8);
    CHECK(!M_Loads());
    EclBuilder_SetArg(&m_Builder, sub, jump, 1, (uint32_t)-12);
    EclBuilder_SetArg(&m_Builder, sub, loop, 1, 4);
    CHECK(!M_Loads());
    EclBuilder_SetArg(&m_Builder, sub, loop, 1, (uint32_t)-32);
    EclBuilder_SetArg(&m_Builder, sub, branch, 3, 1000);
    CHECK(!M_Loads());
    M_TearDown();
}

TEST(load_rejects_a_subroutine_the_file_does_not_have)
{
    M_SetUp("bad_sub");
    const int16_t named[] = {
        ECL_OP_CALL,
        ECL_OP_SPAWN_FOLLOWER,
        ECL_OP_SPAWN,
    };
    for (size_t i = 0; i < sizeof(named) / sizeof(named[0]); i++) {
        EclBuilder_Init(&m_Builder);
        const int32_t sub = EclBuilder_BeginSub(&m_Builder);
        M_INSTR(sub, 0, named[i], 0, 1, 0, 0, 0, 0, 0, 0);
        CHECK(!M_Loads());
    }
    EclBuilder_Init(&m_Builder);
    const int32_t sub = EclBuilder_BeginSub(&m_Builder);
    M_INSTR(sub, 0, ECL_OP_CALL_BOSS, 0, 0, 0);
    M_INSTR(sub, 0, ECL_OP_SET_INTERRUPT, 0, M_NONE, 3);
    M_INSTR(sub, 0, ECL_OP_SET_DEATH_SUB, 0, 0x0001ffff);
    M_INSTR(sub, 0, ECL_OP_START_THREAD, 0, 3, M_NONE);
    M_INSTR(sub, 0, ECL_OP_SET_TIME_CALLBACK, 0x2, 60, 10000);
    CHECK(M_Loads());
    M_INSTR(sub, 0, ECL_OP_SET_LIFE_CALLBACK, 0, 0, 100, 2);
    CHECK(!M_Loads());
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(sub, 0, ECL_OP_SET_DEATH_SUB, 0, 1);
    CHECK(!M_Loads());
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(sub, 0, ECL_OP_START_THREAD, 0, 4, 0);
    CHECK(!M_Loads());
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    const int32_t timeline = EclBuilder_BeginTimeline(&m_Builder);
    const uint32_t spawn[7] = { 1 };
    EclBuilder_Entry(
        &m_Builder, timeline, 0, ECL_TIMELINE_SPAWN_ALWAYS, M_ALL, 32, spawn);
    CHECK(!M_Loads());
    M_TearDown();
}

TEST(load_rejects_a_pattern_function_or_curve_it_does_not_have)
{
    M_SetUp("bad_func");
    const int32_t sub = EclBuilder_BeginSub(&m_Builder);
    M_INSTR(sub, 0, ECL_OP_CALL_FUNC, 0, 31, 0);
    M_INSTR(sub, 0, ECL_OP_SET_FRAME_FUNC, 0, M_NONE, 0);
    M_INSTR(sub, 0, ECL_OP_INTERPOLATE, 0, 0, 0, 7, 0, 0, 0, 0, 0);
    CHECK(M_Loads());
    const int16_t opcodes[] = {
        ECL_OP_CALL_FUNC,
        ECL_OP_SET_FRAME_FUNC,
        ECL_OP_CALL_FUNC,
    };
    const uint32_t funcs[] = { 32, 32, M_NONE };
    for (int32_t i = 0; i < 3; i++) {
        EclBuilder_Init(&m_Builder);
        EclBuilder_BeginSub(&m_Builder);
        M_INSTR(sub, 0, opcodes[i], 0, funcs[i], 0);
        CHECK(!M_Loads());
    }
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(sub, 0, ECL_OP_INTERPOLATE, 0, 0, 0, 8, 0, 0, 0, 0, 0);
    CHECK(!M_Loads());
    M_TearDown();
}

TEST(load_reads_the_texts_of_a_spell_card)
{
    M_SetUp("spell_card");
    const int32_t sub = EclBuilder_BeginSub(&m_Builder);
    char *name = nullptr;
    CHECK(Result_Log(
        Cp932_Encode("封魔", strlen("封魔"), &name), LOG_LEVEL_ERROR));
    const char *const texts[4] = {
        name,
        "comment",
        "note one",
        "0123456789012345678901234567890123456789012345678901234567890123",
    };
    EclBuilder_SpellCard(&m_Builder, sub, 0, 3, 0xcc, 5000000, texts);
    Mem_Free(name);
    CHECK(M_Loads());
    const ECL_INSTR *const instr = EnemyEcl_GetInstr(0, 0);
    CHECK_EQ_STR(instr->text, "封魔");
    CHECK_EQ_STR(instr->comment, "comment");
    CHECK_EQ_STR(instr->note, "note one");
    CHECK_EQ_INT((int32_t)strlen(instr->note2), 64);
    CHECK_EQ_INT(instr->args[1].i, 5000000);

    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_SpellCard(
        &m_Builder, sub, 0, 3, SPELL_CARD_COUNT, 0,
        (const char *const[4]) { "a", "", "", "" });
    CHECK(!M_Loads());
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_SpellCard(
        &m_Builder, sub, 0, 3, 0, 0,
        (const char *const[4]) {
            "012345678901234567890123456789012345678901234567",
            "",
            "",
            "",
        });
    CHECK(!M_Loads());
    M_TearDown();
}

TEST(load_rejects_a_timeline_past_the_file)
{
    M_SetUp("bad_timeline");
    EclBuilder_BeginSub(&m_Builder);
    const int32_t timeline = EclBuilder_BeginTimeline(&m_Builder);
    const uint32_t spawn[7] = { 0 };
    EclBuilder_Entry(
        &m_Builder, timeline, 0, ECL_TIMELINE_SPAWN, M_ALL, 32, spawn);
    const size_t size = M_Build();
    CHECK(!M_LoadBytes(size - 4));
    M_PutU32(8, 0x10000);
    CHECK(!M_LoadBytes(size));
    M_TearDown();
}

TEST(load_picks_the_file_of_the_practice_or_the_last_word)
{
    M_SetUp("paths");
    EclBuilder_BeginSub(&m_Builder);
    const size_t size = M_Build();
    Session_SetStage(STAGE_4B);
    CHECK(M_LoadBytesAs("ecldata4b.ecl", size));
    Session_SetSpellCardPractice(true);
    Session_SetPracticeSpellCard(3);
    CHECK(!Result_Log(EnemyEcl_Load(), LOG_LEVEL_INFO));
    CHECK(M_LoadBytesAs("ecldata4bsp.ecl", size));
    Session_SetPracticeSpellCard(SPELL_CARD_FIRST_LAST_WORD + 11);
    CHECK(!Result_Log(EnemyEcl_Load(), LOG_LEVEL_INFO));
    CHECK(M_LoadBytesAs("ecldata_sk.ecl", size));
    M_TearDown();
}

// Returns the folder of the retail data that $TH08_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH08_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH08_DATA names no folder of th08 1.00d");
    }
    return dir;
}

// Loads every script file of the retail game: each stage's, each stage's
// spell card practice file and each Last Word's.
TEST(every_retail_file_loads)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    Session_Reset();
    for (int32_t stage = 0; stage < STAGE_COUNT; stage++) {
        Session_SetStage(stage);
        Session_SetSpellCardPractice(false);
        CHECK(Result_Log(EnemyEcl_Load(), LOG_LEVEL_ERROR));
        Session_SetSpellCardPractice(true);
        Session_SetPracticeSpellCard(0);
        CHECK(Result_Log(EnemyEcl_Load(), LOG_LEVEL_ERROR));
    }
    for (int32_t card = SPELL_CARD_FIRST_LAST_WORD; card < SPELL_CARD_COUNT;
         card++) {
        Session_SetPracticeSpellCard((int16_t)card);
        CHECK(Result_Log(EnemyEcl_Load(), LOG_LEVEL_ERROR));
    }
    EnemyEcl_Free();
    Th08Data_Unmount();
}
