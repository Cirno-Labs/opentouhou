#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_data.h"
#include "tests/th08/th08_ecl_builder.h"
#include "th08/ascii.h"
#include "th08/data.h"
#include "th08/enemy/ecl/file.h"
#include "th08/enemy/ecl/vars.h"
#include "th08/saves.h"
#include "th08/session.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/math/common.h"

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

static ENEMY m_Enemy;
static ENEMY m_Boss;

// Sets enemy up as EnemyPool_Spawn would leave it, at frame 0 of sub.
static void M_InitEnemy(ENEMY *const enemy, const int16_t sub)
{
    memset(enemy, 0, sizeof(*enemy));
    enemy->life = 1;
    enemy->script.death_sub = -1;
    enemy->script.pending_interrupt = -1;
    enemy->script.state.frame_func = ECL_FUNC_NONE;
    enemy->turns.left = -1;
    EnemyEcl_StartSub(&enemy->script.state, sub);
}

static void M_SetUpRun(const char *const case_name)
{
    M_SetUp(case_name);
    Session_SetDifficulty(0);
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_EnemyPoolState, 0, sizeof(fake_EnemyPoolState));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Enemy, 0, sizeof(fake_Enemy));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_GuiState, 0, sizeof(fake_GuiState));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Stage, 0, sizeof(fake_Stage));
    memset(&fake_SpellCard, 0, sizeof(fake_SpellCard));
}

static void M_TearDownRun(void)
{
    for (int32_t i = 0; i < ECL_THREAD_COUNT; i++) {
        Mem_Free(m_Enemy.script.threads[i]);
        m_Enemy.script.threads[i] = nullptr;
    }
    M_TearDown();
}

static void M_Start(void)
{
    CHECK(M_Loads());
    M_InitEnemy(&m_Enemy, 0);
}

static ECL_RUN M_Frame(void)
{
    return EnemyEcl_RunEnemy(&m_Enemy);
}

static void M_Frames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        CHECK(M_Frame() == ECL_RUN_CONTINUE);
    }
}

static int32_t *M_Ints(void)
{
    return m_Enemy.script.state.vars.ints;
}

static float *M_Floats(void)
{
    return m_Enemy.script.state.vars.floats;
}

// Points word index of the jump at offset in sub to the instruction at
// target.
static void M_Target(
    const int32_t sub, const int32_t offset, const int32_t index,
    const int32_t target)
{
    EclBuilder_SetArg(
        &m_Builder, sub, offset, index, (uint32_t)(target - offset));
}

TEST(run_steps_the_instructions_due_on_each_frame)
{
    M_SetUpRun("run_frames");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_INT, 1, 10000, 1);
    M_INSTR(0, 2, ECL_OP_SET_INT, 1, 10001, 2);
    EclBuilder_Instr(
        &m_Builder, 0, 2, ECL_OP_SET_INT, 1 << 2, 1,
        (const uint32_t[]) { 10002, 3 }, 2);
    M_NOARGS(0, 3, ECL_OP_DELETE);
    M_Start();
    M_Frames(2);
    CHECK_EQ_INT(M_Ints()[0], 1);
    CHECK_EQ_INT(M_Ints()[1], 0);
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[1], 2);
    CHECK_EQ_INT(M_Ints()[2], 0);
    CHECK(M_Frame() == ECL_RUN_DELETE);
    M_TearDownRun();
}

TEST(run_needs_every_bit_of_the_difficulty_and_the_youkai_mask)
{
    M_SetUpRun("run_youkai_mask");
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_Instr(
        &m_Builder, 0, 0, ECL_OP_SET_INT, 0x01, 1,
        (const uint32_t[]) { 10000, 1 }, 2);
    EclBuilder_Instr(
        &m_Builder, 0, 0, ECL_OP_SET_INT, 0x41, 1,
        (const uint32_t[]) { 10001, 2 }, 2);
    M_Start();
    m_Enemy.script.youkai_mask = 0x40;
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[0], 0);
    CHECK_EQ_INT(M_Ints()[1], 2);
    M_TearDownRun();
}

TEST(run_loop_counts_down_in_the_instruction)
{
    M_SetUpRun("run_loop");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_INCREMENT, 1, 10000);
    const int32_t loop = M_INSTR(0, 1, ECL_OP_LOOP, 0, 0, 0, 3);
    M_Target(0, loop, 1, 0);
    M_Start();
    M_Frames(4);
    CHECK_EQ_INT(M_Ints()[0], 3);
    CHECK_EQ_INT(EnemyEcl_GetInstr(0, 1)->args[2].i, 0);
    M_TearDownRun();
}

TEST(run_jumps_on_int_and_float_comparisons)
{
    M_SetUpRun("run_jumps");
    EclBuilder_BeginSub(&m_Builder);
    const int32_t less = M_INSTR(0, 0, ECL_OP_JUMP_LESS_INT, 0, 1, 2, 5, 0);
    M_INSTR(0, 0, ECL_OP_SET_INT, 1, 10001, 1);
    const int32_t target = M_INSTR(0, 5, ECL_OP_SET_INT, 1, 10000, 9);
    const int32_t equal =
        M_INSTR(0, 5, ECL_OP_JUMP_EQUAL_FLOAT, 0, M_F(1.0f), M_F(2.0f), 5, 0);
    const int32_t last = M_INSTR(0, 5, ECL_OP_SET_INT, 1, 10002, 4);
    M_Target(0, less, 3, target);
    M_Target(0, equal, 3, last);
    M_Start();
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[0], 9);
    CHECK_EQ_INT(M_Ints()[1], 0);
    CHECK_EQ_INT(M_Ints()[2], 4);
    CHECK_EQ_INT(m_Enemy.script.state.timer.current, 6);
    M_TearDownRun();
}

TEST(run_wait_holds_the_instructions_and_the_timer)
{
    M_SetUpRun("run_wait");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_WAIT, 0, 2);
    M_INSTR(0, 1, ECL_OP_SET_INT, 1, 10000, 1);
    M_Start();
    M_Frames(3);
    CHECK_EQ_INT(M_Ints()[0], 0);
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[0], 1);
    M_TearDownRun();
}

TEST(run_call_passes_the_call_arguments_and_returns)
{
    M_SetUpRun("run_call");
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_INT, 1, 10061, 5);
    M_INSTR(0, 0, ECL_OP_CALL, 0, 1);
    M_INSTR(0, 0, ECL_OP_SET_INT, 1, 10001, 7);
    M_INSTR(1, 0, ECL_OP_SET_INT, 3, 10008, 10053);
    M_INSTR(1, 0, ECL_OP_SET_INT, 1, 10000, 3);
    M_NOARGS(1, 0, ECL_OP_RETURN);
    M_Start();
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.script.ints[0], 5);
    CHECK_EQ_INT(M_Ints()[0], 0);
    CHECK_EQ_INT(M_Ints()[1], 7);
    CHECK_EQ_INT(m_Enemy.script.state.vars.args.ints[0], 0);
    CHECK_EQ_INT(m_Enemy.script.depth, 0);
    M_TearDownRun();
}

TEST(run_call_without_a_stack_keeps_the_depth)
{
    M_SetUpRun("run_call_no_stack");
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_CALL, 0, 1);
    M_INSTR(1, 0, ECL_OP_SET_INT, 1, 10000, 3);
    M_Start();
    m_Enemy.flags.no_call_stack = true;
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.script.depth, 0);
    CHECK_EQ_INT(m_Enemy.script.saved_depth, 0);
    CHECK_EQ_INT(m_Enemy.script.state.sub, 1);
    CHECK_EQ_INT(M_Ints()[0], 3);
    M_TearDownRun();
}

TEST(run_interrupt_now_resumes_after_it)
{
    M_SetUpRun("run_interrupt");
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_INTERRUPT, 0, 2);
    M_INSTR(0, 0, ECL_OP_SET_INT, 1, 10001, 7);
    M_INSTR(1, 0, ECL_OP_INCREMENT, 1, 10008);
    M_NOARGS(1, 0, ECL_OP_RETURN);
    M_Start();
    m_Enemy.script.interrupts[2] = 1;
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.script.ints[0], 1);
    CHECK_EQ_INT(M_Ints()[1], 7);
    CHECK_EQ_INT(m_Enemy.script.pending_interrupt, -1);
    CHECK_EQ_INT(m_Enemy.script.depth, 0);
    M_TearDownRun();
}

TEST(run_pending_interrupt_skips_the_next_instruction)
{
    M_SetUpRun("run_pending_interrupt");
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 1, ECL_OP_SET_INT, 1, 10000, 1);
    M_INSTR(0, 1, ECL_OP_SET_INT, 1, 10001, 2);
    M_NOARGS(1, 0, ECL_OP_RETURN);
    M_Start();
    M_Frames(1);
    m_Enemy.script.interrupts[0] = 1;
    m_Enemy.script.pending_interrupt = 0;
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[0], 0);
    CHECK_EQ_INT(M_Ints()[1], 2);
    M_TearDownRun();
}

TEST(run_timer_add_jumps_ahead)
{
    M_SetUpRun("run_add_time");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_ADD_TIME, 0, 9);
    M_INSTR(0, 10, ECL_OP_SET_INT, 1, 10000, 1);
    M_Start();
    M_Frames(2);
    CHECK_EQ_INT(M_Ints()[0], 1);
    M_TearDownRun();
}

TEST(threads_run_after_the_main_context_with_its_variables)
{
    M_SetUpRun("threads");
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_INT, 1, 10000, 4);
    M_INSTR(0, 0, ECL_OP_START_THREAD, 0, 2, 1);
    M_INSTR(0, 0, ECL_OP_SET_INT, 1, 10001, 6);
    M_INSTR(1, 0, ECL_OP_ADD_ASSIGN_INT, 1, 10000, 1);
    M_INSTR(1, 0, ECL_OP_SET_INT, 3, 10008, 10000);
    M_INSTR(1, 1, ECL_OP_SET_INT, 1, 10009, 8);
    M_NOARGS(1, 1, ECL_OP_RETURN);
    M_Start();
    M_Frames(1);
    const ENEMY_THREAD *const thread = m_Enemy.script.threads[2];
    CHECK(thread != nullptr);
    CHECK_EQ_INT(thread->sub, 1);
    CHECK_EQ_INT(thread->state.thread, 3);
    CHECK_EQ_INT(thread->state.vars.ints[0], 5);
    CHECK_EQ_INT(m_Enemy.script.ints[0], 5);
    CHECK_EQ_INT(M_Ints()[0], 4);
    CHECK_EQ_INT(M_Ints()[1], 6);
    CHECK(m_Enemy.script.current == &m_Enemy.script.state);
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.script.ints[1], 8);
    CHECK(m_Enemy.script.threads[2] == nullptr);
    CHECK(m_Enemy.script.current == &m_Enemy.script.state);
    CHECK_EQ_INT(m_Enemy.script.depth, 0);
    M_TearDownRun();
}

TEST(threads_keep_their_own_call_depth)
{
    M_SetUpRun("threads_depth");
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_START_THREAD, 0, 0, 1);
    M_INSTR(0, 0, ECL_OP_CALL, 0, 2);
    M_INSTR(1, 0, ECL_OP_CALL, 0, 2);
    M_INSTR(2, 0, ECL_OP_INCREMENT, 1, 10008);
    M_Start();
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.script.ints[0], 2);
    CHECK_EQ_INT(m_Enemy.script.saved_depth, 1);
    CHECK_EQ_INT(m_Enemy.script.threads[0]->depth, 1);
    CHECK_EQ_INT(m_Enemy.script.threads[0]->stack[0].sub, 1);
    CHECK_EQ_INT(m_Enemy.script.stack[0].sub, 0);
    M_TearDownRun();
}

TEST(a_negative_thread_subroutine_frees_the_thread)
{
    M_SetUpRun("threads_free");
    EclBuilder_BeginSub(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_START_THREAD, 0, 1, 1);
    M_INSTR(0, 1, ECL_OP_START_THREAD, 0, 1, M_NONE);
    M_Start();
    M_Frames(1);
    CHECK(m_Enemy.script.threads[1] != nullptr);
    M_Frames(1);
    CHECK(m_Enemy.script.threads[1] == nullptr);
    M_TearDownRun();
}

TEST(a_curve_on_the_position_becomes_a_velocity)
{
    M_SetUpRun("curve_position");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(
        0, 0, ECL_OP_INTERPOLATE, 0, M_F(10042.0f), 4, 0, 0, M_F(0.0f),
        M_F(8.0f), 0, 0);
    M_INSTR(
        0, 0, ECL_OP_INTERPOLATE, 0, M_F(10016.0f), 2, 7, 0, M_F(0.0f),
        M_F(4.0f), 0, 0);
    M_Start();
    M_Frames(1);
    CHECK(m_Enemy.move.pos.x == 0.0f);
    CHECK(m_Enemy.move.velocity.x == 2.0f);
    CHECK(M_Floats()[0] == 2.0f);
    M_Frames(1);
    CHECK(M_Floats()[0] == 4.0f);
    CHECK(!m_Enemy.script.state.interps[1].active);
    CHECK(m_Enemy.script.state.interps[0].active);
    M_TearDownRun();
}

TEST(operands_name_different_variables_in_each_table)
{
    M_SetUpRun("operands");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_FLOAT, 1, M_F(10042.0f), M_F(30.0f));
    M_INSTR(0, 0, ECL_OP_SET_INT, 3, 10000, 10042);
    M_INSTR(0, 0, ECL_OP_SET_FLOAT, 3, M_F(10016.0f), M_F(10079.0f));
    M_INSTR(0, 0, ECL_OP_SET_INT, 3, 10001, 10079);
    M_INSTR(0, 0, ECL_OP_SET_FLOAT, 1, M_F(10045.0f), M_F(1.0f));
    M_INSTR(0, 0, ECL_OP_SET_INT, 1, 10041, 20);
    M_INSTR(0, 0, ECL_OP_SET_INT, 3, 10002, 10051);
    M_Start();
    m_Enemy.move.origin.x = 2.0f;
    m_Enemy.move.delta.x = 5.0f;
    m_Enemy.life = 77;
    fake_PlayerState.pos.x = 50.0f;
    M_Frames(1);
    CHECK(m_Enemy.move.pos.x == 30.0f);
    CHECK_EQ_INT(M_Ints()[0], 32);
    CHECK(M_Floats()[0] == 5.0f);
    CHECK_EQ_INT(M_Ints()[1], 10079);
    CHECK(g_Player->pos.x == 50.0f);
    CHECK_EQ_INT(g_Session->rank.value, 20);
    CHECK_EQ_INT(M_Ints()[2], 77);
    M_TearDownRun();
}

TEST(polar_rounds_each_product_once)
{
    M_SetUpRun("polar");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(
        0, 0, ECL_OP_POLAR_NORMALIZED, 3, M_F(10016.0f), M_F(10017.0f),
        M_F(2.5f), M_F(5.0f));
    M_INSTR(
        0, 0, ECL_OP_POLAR, 3, M_F(10018.0f), M_F(10019.0f), M_F(2.5f),
        M_F(5.0f));
    M_Start();
    M_Frames(1);
    // Rounding cos and sin to float before the multiply gives
    // -0x1.005daep+2 and 0x1.7f05acp+1.
    CHECK(M_Floats()[0] == -0x1.005db0p+2f);
    CHECK(M_Floats()[1] == 0x1.7f05aep+1f);
    CHECK(M_Floats()[2] == -0x1.005db0p+2f);
    CHECK(M_Floats()[3] == 0x1.7f05aep+1f);
    M_TearDownRun();
}

TEST(call_arguments_last_across_loads)
{
    M_SetUpRun("call_args");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_INT, 1, 10062, 12);
    M_Start();
    M_Frames(1);
    CHECK(M_Loads());
    ECL_VARS vars = {};
    EnemyEcl_CopySharedVars(&vars);
    CHECK_EQ_INT(vars.args.ints[1], 12);
    M_TearDownRun();
}

TEST(get_boss_reads_the_operand_in_the_boss_context)
{
    M_SetUpRun("boss_operand");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_GET_BOSS_INT, 3, 10000, 10008, 1);
    M_INSTR(0, 0, ECL_OP_GET_BOSS_FLOAT, 3, M_F(10016.0f), M_F(10024.0f), 3);
    M_Start();
    M_InitEnemy(&m_Boss, 0);
    m_Boss.script.current = &m_Boss.script.state;
    m_Boss.script.ints[0] = 41;
    fake_EnemyPoolState.bosses[1] = &m_Boss;
    M_Floats()[0] = 6.0f;
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[0], 41);
    CHECK(M_Floats()[0] == 6.0f);
    M_TearDownRun();
}

TEST(the_interval_fires_the_held_instruction_with_the_rank)
{
    M_SetUpRun("interval");
    EclBuilder_BeginSub(&m_Builder);
    M_Start();
    Session_SetRank(32);
    m_Enemy.shots.interval = 2;
    m_Enemy.shots.rank_columns_high = 2;
    m_Enemy.shots.fire_instr = (ECL_INSTR) {
        .opcode = ECL_OP_FIRE_FAN,
        .param_mask = 1 << 2,
        .args = { { .i = 0x00030002 },
                  { .i = 10000 },
                  { .i = 1 },
                  { .f = 2.0f },
                  { .f = 1.0f }, },
    };
    M_Ints()[0] = 4;
    M_Frames(1);
    CHECK_EQ_INT(fake_Bullet.fire_count, 0);
    M_Frames(1);
    CHECK_EQ_INT(fake_Bullet.fire_count, 1);
    CHECK_EQ_INT(fake_Bullet.fired.type, 2);
    CHECK_EQ_INT(fake_Bullet.fired.color, 3);
    CHECK_EQ_INT(fake_Bullet.fired.aim, ECL_OP_FIRE_FAN - 96);
    CHECK_EQ_INT(fake_Bullet.fired.columns, 6);
    CHECK_EQ_INT(fake_Bullet.fired.rows, 1);
    M_TearDownRun();
}

TEST(a_move_by_angle_counts_down_its_duration)
{
    M_SetUpRun("move_angle");
    EclBuilder_BeginSub(&m_Builder);
    M_Start();
    m_Enemy.flags.move = ENEMY_MOVE_ANGLE;
    m_Enemy.move.speed = 2.0f;
    m_Enemy.move.acceleration = 1.0f;
    m_Enemy.move.duration = 2;
    Timer_Set(&m_Enemy.move.timer, 2);
    M_Frames(1);
    CHECK(m_Enemy.move.speed == 3.0f);
    CHECK(m_Enemy.move.velocity.x == 3.0f);
    CHECK(m_Enemy.flags.move == ENEMY_MOVE_ANGLE);
    M_Frames(1);
    CHECK(m_Enemy.flags.move == ENEMY_MOVE_VELOCITY);
    M_TearDownRun();
}

TEST(position_is_set_flat)
{
    M_SetUpRun("set_pos");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_POS, 0, M_F(16.0f), M_F(32.0f), M_F(8.0f));
    M_Start();
    m_Enemy.move.pos.z = 4.0f;
    M_Frames(1);
    CHECK(m_Enemy.move.pos.x == 16.0f);
    CHECK(m_Enemy.move.pos.y == 32.0f);
    CHECK(m_Enemy.move.pos.z == 0.0f);
    M_TearDownRun();
}

TEST(move_to_measures_from_the_shown_position)
{
    M_SetUpRun("move_to");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_MOVE_TO, 0, 4, 9, M_F(30.0f), M_F(40.0f));
    M_Start();
    m_Enemy.move.pos = (VEC3) { 10.0f, 20.0f, 0.0f };
    m_Enemy.move.origin = (VEC3) { 5.0f, 5.0f, 0.0f };
    m_Enemy.move.velocity = (VEC3) { 1.0f, 1.0f, 0.0f };
    m_Enemy.flags.mirrored = true;
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK(m_Enemy.flags.move == ENEMY_MOVE_TO);
    CHECK_EQ_INT(m_Enemy.flags.ease, 1);
    CHECK_EQ_INT(m_Enemy.move.duration, 4);
    CHECK(m_Enemy.move.start.x == 10.0f);
    CHECK(m_Enemy.move.delta.x == -15.0f);
    CHECK(m_Enemy.move.delta.y == 15.0f);
    M_TearDownRun();
}

TEST(motion_and_untimed_angle_moves_stop_the_timer)
{
    M_SetUpRun("motion");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_MOTION, 0, M_F(1.0f), M_F(2.0f));
    M_INSTR(0, 1, ECL_OP_MOVE_ANGLE, 0, 0, 0, M_F(0.5f), M_F(3.0f));
    M_INSTR(
        0, 2, ECL_OP_MOVE_AT_PLAYER, 0, (uint32_t)-2, 0, M_F(0.25f), M_F(4.0f));
    M_Start();
    m_Enemy.move.duration = 9;
    M_Frames(1);
    CHECK(m_Enemy.flags.move == ENEMY_MOVE_ANGLE);
    CHECK(m_Enemy.move.speed == 2.0f);
    CHECK_EQ_INT(m_Enemy.move.duration, 0);
    m_Enemy.flags.move = ENEMY_MOVE_VELOCITY;
    M_Frames(1);
    CHECK(m_Enemy.move.speed == 3.0f);
    CHECK(m_Enemy.flags.move == ENEMY_MOVE_ANGLE);
    M_Frames(1);
    CHECK(m_Enemy.move.angle == 0.25f);
    CHECK(m_Enemy.move.speed == 4.0f);
    CHECK_EQ_INT(m_Enemy.move.duration, -2);
    M_TearDownRun();
}

TEST(timed_angle_move_starts_from_the_shown_position_mirrored)
{
    M_SetUpRun("move_angle_timed");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_MOVE_ANGLE, 0, 2, 12, M_F(0.0f), M_F(3.0f));
    M_Start();
    m_Enemy.move.pos = (VEC3) { 10.0f, 0.0f, 0.0f };
    m_Enemy.move.origin = (VEC3) { 1.0f, 2.0f, 0.0f };
    m_Enemy.flags.mirrored = true;
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK(m_Enemy.move.start.x == 11.0f);
    CHECK(m_Enemy.move.start.y == 2.0f);
    CHECK(m_Enemy.move.delta.x == -6.0f);
    CHECK_EQ_INT(m_Enemy.flags.ease, 4);
    CHECK_EQ_INT(m_Enemy.move.duration, 2);
    M_TearDownRun();
}

TEST(random_angle_turns_from_the_bounds)
{
    M_SetUpRun("random_angle");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(
        0, 0, ECL_OP_SET_BOUNDS, 0, M_F(0.0f), M_F(0.0f), M_F(384.0f),
        M_F(448.0f));
    M_INSTR(0, 0, ECL_OP_RANDOM_ANGLE_IN_BOUNDS, 0, 0, 0, M_F(2.0f));
    M_INSTR(0, 1, ECL_OP_RANDOM_ANGLE_TO_ROOM, 0, 0, 0, M_F(5.0f));
    M_NOARGS(0, 2, ECL_OP_CLEAR_BOUNDS);
    M_Start();
    m_Enemy.move.pos = (VEC3) { 40.0f, 20.0f, 0.0f };
    fake_PlayerState.pos.x = 200.0f;
    for (int32_t i = 0; i < 2; i++) {
        M_Frames(1);
        CHECK(m_Enemy.flags.clamp_pos);
        CHECK(m_Enemy.flags.move == ENEMY_MOVE_ANGLE);
        CHECK(m_Enemy.move.angle >= 0.0f);
        CHECK(m_Enemy.move.angle <= MATH_PI);
    }
    CHECK(m_Enemy.move.speed == 5.0f);
    M_Frames(1);
    CHECK(!m_Enemy.flags.clamp_pos);
    M_TearDownRun();
}

TEST(circle_moves_set_the_circle)
{
    M_SetUpRun("circle");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(
        0, 0, ECL_OP_MOVE_CIRCLE, 0, 5, M_F(1.0f), M_F(2.0f), M_F(0.5f),
        M_F(0.1f), M_F(8.0f), M_F(1.0f));
    M_INSTR(
        0, 1, ECL_OP_MOVE_CIRCLE_HERE, 0, 6, M_F(1.5f), M_F(0.2f), M_F(2.0f));
    M_INSTR(0, 2, ECL_OP_TIME_CIRCLE_MOVE, 0, 7, M_F(0.3f), M_F(3.0f));
    M_Start();
    M_Frames(1);
    CHECK(m_Enemy.flags.move == ENEMY_MOVE_CIRCLE);
    CHECK(m_Enemy.move.start.x == 1.0f);
    CHECK(m_Enemy.move.circle.radius == 9.0f);
    m_Enemy.move.pos = (VEC3) { 7.0f, 8.0f, 0.0f };
    M_Frames(1);
    CHECK(m_Enemy.move.start.x == 7.0f);
    CHECK(m_Enemy.move.circle.radius == 2.0f);
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.move.duration, 7);
    CHECK(m_Enemy.move.circle.angular_velocity == 0.3f);
    CHECK(m_Enemy.move.circle.radius_velocity == 3.0f);
    M_TearDownRun();
}

TEST(fire_shoots_from_the_shown_position_or_keeps_the_instruction)
{
    M_SetUpRun("fire");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_SHOT_OFFSET, 0, M_F(1.0f), M_F(2.0f), M_F(3.0f));
    M_INSTR(0, 0, ECL_OP_FIRE_RING, 0, 0x00040005, 3, 1, M_F(2.0f), 0, 0, 0, 0);
    M_NOARGS(0, 1, ECL_OP_HOLD_FIRE);
    M_INSTR(0, 1, ECL_OP_FIRE_FAN, 0, 0x00040005, 7, 1, M_F(2.0f), 0, 0, 0, 0);
    M_NOARGS(0, 2, ECL_OP_RELEASE_FIRE);
    M_NOARGS(0, 2, ECL_OP_FIRE_AGAIN);
    M_INSTR(0, 3, ECL_OP_FIRE_FAN, 0, 0x00040005, 7, 1, M_F(2.0f), 0, 0, 0, 0);
    M_Start();
    Session_SetRank(16);
    m_Enemy.move.pos = (VEC3) { 10.0f, 20.0f, 0.0f };
    m_Enemy.move.origin = (VEC3) { 5.0f, 5.0f, 0.0f };
    M_Frames(1);
    CHECK_EQ_INT(fake_Bullet.fire_count, 1);
    CHECK(fake_Bullet.fired.pos.x == 16.0f);
    CHECK(fake_Bullet.fired.pos.y == 27.0f);
    CHECK(fake_Bullet.fired.pos.z == 0.0f);
    CHECK_EQ_INT(fake_Bullet.fired.aim, ECL_OP_FIRE_RING - 96);
    CHECK_EQ_INT(fake_Bullet.fired.columns, 3);
    M_Frames(1);
    CHECK_EQ_INT(fake_Bullet.fire_count, 1);
    CHECK_EQ_INT(m_Enemy.shots.fire_instr.args[1].i, 7);
    M_Frames(1);
    CHECK_EQ_INT(fake_Bullet.fire_count, 2);
    CHECK(fake_Bullet.fired.pos.x == 11.0f);
    m_Enemy.life = 0;
    M_Frames(1);
    CHECK_EQ_INT(fake_Bullet.fire_count, 2);
    M_TearDownRun();
}

TEST(interval_shrinks_with_the_rank)
{
    M_SetUpRun("interval_rank");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_INTERVAL, 0, 10);
    M_INSTR(0, 1, ECL_OP_SET_INTERVAL_RANDOM, 0, 20);
    M_INSTR(0, 2, ECL_OP_SET_INTERVAL, 0, 0);
    M_Start();
    Session_SetRank(32);
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.shots.interval, 8);
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.shots.interval, 16);
    CHECK(m_Enemy.shots.timer.current < 17);
    m_Enemy.shots.timer.current = 5;
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.shots.interval, 0);
    CHECK_EQ_INT(m_Enemy.shots.timer.current, 5);
    M_TearDownRun();
}

TEST(shot_setters_fill_the_shooter)
{
    M_SetUpRun("shot_setters");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(
        0, 0, ECL_OP_SET_SHOT_COMMAND, 0, 2, 0x40, 1, 30, 4, M_F(0.5f),
        M_F(1.5f));
    M_INSTR(0, 0, ECL_OP_SET_SHOT_SOUND, 0, 6, 9);
    M_INSTR(0, 0, ECL_OP_SET_RANK_GROWTH, 0, M_F(-1.0f), M_F(1.0f), 1, 2, 3, 4);
    M_INSTR(0, 0, ECL_OP_SET_MIN_SHOT_DISTANCE, 0, M_F(3.0f));
    M_INSTR(0, 1, ECL_OP_SET_SHOT_SOUND, 0, (uint32_t)-1, 2);
    M_Start();
    M_Frames(1);
    const BULLET_COMMAND *const command = &m_Enemy.shots.shooter.commands[2];
    CHECK_EQ_INT(command->flag, 0x40);
    CHECK(command->concurrent);
    CHECK_EQ_INT(command->frames, 30);
    CHECK_EQ_INT(command->count, 4);
    CHECK(command->args[1] == 1.5f);
    CHECK_EQ_INT(m_Enemy.shots.shooter.sound, 6);
    CHECK(m_Enemy.shots.shooter.flags & BULLET_FLAG_SOUND);
    CHECK_EQ_INT(m_Enemy.shots.shooter.bullet_sound, 9);
    CHECK(m_Enemy.shots.rank_speed_low == -1.0f);
    CHECK_EQ_INT(m_Enemy.shots.rank_rows_high, 4);
    CHECK(m_Enemy.shots.min_distance_sq == 9.0f);
    M_Frames(1);
    CHECK(!(m_Enemy.shots.shooter.flags & BULLET_FLAG_SOUND));
    CHECK_EQ_INT(m_Enemy.shots.shooter.bullet_sound, 2);
    M_TearDownRun();
}

TEST(clears_reach_the_bullet_pool)
{
    M_SetUpRun("bullet_clears");
    EclBuilder_BeginSub(&m_Builder);
    M_NOARGS(0, 0, ECL_OP_CLEAR_BULLETS);
    M_NOARGS(0, 0, ECL_OP_DELETE_BULLETS);
    M_INSTR(0, 0, ECL_OP_CLEAR_BULLETS_IN_CIRCLE, 0, M_F(32.0f));
    M_Start();
    M_Frames(1);
    CHECK_EQ_INT(fake_Bullet.clear_to_items_count, 1);
    CHECK_EQ_INT(fake_Bullet.clear_count, 1);
    CHECK_EQ_INT(fake_Bullet.clear_circle_count, 1);
    M_TearDownRun();
}

TEST(laser_opcodes_change_the_laser_of_a_slot)
{
    M_SetUpRun("lasers");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_LASER_INDEX, 0, 3);
    M_INSTR(
        0, 0, ECL_OP_LASER, 0, 0x00020001, M_F(0.5f), M_F(1.0f), M_F(0.0f),
        M_F(0.0f), M_F(200.0f), M_F(16.0f), 30, 60, 20, 10, 5, 0);
    M_INSTR(0, 0, ECL_OP_TEST_LASER, 0, 3);
    M_INSTR(0, 1, ECL_OP_TEST_LASER, 0, 3);
    M_INSTR(0, 1, ECL_OP_MOVE_LASER, 0, 3, M_F(1.0f), M_F(2.0f), M_F(3.0f));
    M_INSTR(0, 1, ECL_OP_SET_LASER_LENGTH, 0, 3, M_F(99.0f));
    M_INSTR(0, 1, ECL_OP_SET_LASER_OFFSETS, 0, 3, M_F(4.0f), M_F(5.0f));
    M_INSTR(0, 1, ECL_OP_TURN_LASER, 0, 3, M_F(0.25f));
    M_INSTR(0, 1, ECL_OP_END_LASER, 0, 3);
    M_NOARGS(0, 2, ECL_OP_FORGET_LASERS);
    M_Start();
    m_Enemy.move.pos = (VEC3) { 10.0f, 20.0f, 0.0f };
    M_Frames(1);
    LASER *const laser = m_Enemy.shots.lasers[3];
    CHECK(laser != nullptr);
    CHECK_EQ_INT(m_Enemy.script.state.vars.ints2[2], 0);
    laser->active = true;
    laser->shown_width = 6.0f;
    laser->angle = 0.5f;
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.script.state.vars.ints2[2], 1);
    CHECK(laser->pos.x == 11.0f);
    CHECK(laser->pos.z == 3.0f);
    CHECK(laser->max_length == 99.0f);
    CHECK(laser->end_offset == 5.0f);
    CHECK(laser->angle == 0.75f);
    CHECK(laser->state == LASER_ENDING);
    CHECK(laser->width == 6.0f);
    M_Frames(1);
    CHECK(m_Enemy.shots.lasers[3] == nullptr);
    M_TearDownRun();
}

TEST(flag_setters_take_their_bits)
{
    M_SetUpRun("flags");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_FLAGS, 0, 0x2a);
    M_INSTR(0, 1, ECL_OP_ADD_FLAGS, 0, 0x5);
    M_INSTR(0, 2, ECL_OP_REMOVE_FLAGS, 0, 0x2e);
    M_INSTR(0, 2, ECL_OP_SET_EMITS_EFFECT, 0, 3);
    M_INSTR(0, 2, ECL_OP_SET_ROTATE_SPRITE, 0, 0x101);
    M_INSTR(0, 2, ECL_OP_SET_GRAZEABLE, 0, 1);
    M_INSTR(0, 2, ECL_OP_SET_HALTED_BY_BOMB, 0, 2);
    M_INSTR(0, 2, ECL_OP_SET_INTANGIBLE_IN_BOMB, 0, 1);
    M_INSTR(0, 2, ECL_OP_SET_HITBOX, 0, M_F(4.0f), M_F(6.0f));
    M_INSTR(0, 2, ECL_OP_SET_INVULNERABLE, 0, 60);
    M_Start();
    EFFECT effect = {};
    m_Enemy.attached_effect = &effect;
    M_Frames(1);
    CHECK(m_Enemy.flags.hit_by_shots);
    CHECK(!m_Enemy.flags.shootable);
    CHECK(m_Enemy.flags.takes_damage);
    CHECK(m_Enemy.flags.hidden);
    CHECK(!m_Enemy.flags.stays_off_screen);
    CHECK(m_Enemy.flags.undying);
    M_Frames(1);
    CHECK(!m_Enemy.flags.hit_by_shots);
    CHECK(!m_Enemy.flags.takes_damage);
    CHECK(m_Enemy.flags.undying);
    M_Frames(1);
    CHECK(!m_Enemy.flags.hit_by_shots);
    CHECK(m_Enemy.flags.shootable);
    CHECK(effect.vm.use_color2);
    CHECK(m_Enemy.flags.takes_damage);
    CHECK(!m_Enemy.flags.hidden);
    CHECK(!m_Enemy.flags.undying);
    CHECK(m_Enemy.flags.emits_sparks);
    CHECK(m_Enemy.flags.rotate_sprite);
    CHECK(m_Enemy.flags.grazeable);
    CHECK_EQ_INT(m_Enemy.draw_list, ENEMY_DRAW_HIGH);
    CHECK(!m_Enemy.flags.halted_by_bomb);
    CHECK(m_Enemy.flags.intangible_during_bomb);
    CHECK(m_Enemy.hitbox_size.y == 6.0f);
    CHECK_EQ_INT(m_Enemy.invulnerable_timer.current, 60);
    M_TearDownRun();
}

TEST(boss_slot_sets_the_boss_bar_and_releases_it)
{
    M_SetUpRun("boss_slot");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_BOSS, 0, 0);
    M_INSTR(0, 0, ECL_OP_SET_LIFE, 0, 200);
    M_INSTR(0, 0, ECL_OP_SET_BOSS_SECTION, 0, 1, 100, 50, 3);
    M_INSTR(0, 0, ECL_OP_SET_BOSS_LIVES, 0, 2);
    M_INSTR(0, 1, ECL_OP_SET_PHASE_LIFE, 0, 150);
    M_INSTR(0, 1, ECL_OP_SET_BOSS, 0, (uint32_t)-1);
    M_Start();
    m_Enemy.shots.min_distance_sq = 4.0f;
    M_Frames(1);
    CHECK(fake_EnemyPoolState.bosses[0] == &m_Enemy);
    CHECK(fake_GuiState.boss.present);
    CHECK(m_Enemy.flags.boss);
    CHECK(m_Enemy.shots.min_distance_sq == 0.0f);
    CHECK_EQ_INT(g_AsciiText->boss_markers[0].pending_interrupt, 1);
    CHECK_EQ_INT(m_Enemy.life, 200);
    CHECK_EQ_INT(m_Enemy.max_life, 200);
    CHECK(fake_GuiState.boss.sections[1].end == 0.5f);
    CHECK(fake_GuiState.boss.sections[1].start == 0.25f);
    CHECK_EQ_INT(fake_GuiState.boss.sections[1].color, 3);
    CHECK_EQ_INT(fake_GuiState.boss.lives, 2);
    CHECK_EQ_INT(g_Session->run.progress_frames, 1800);
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.callbacks.phase_life, 150);
    CHECK(fake_EnemyPoolState.bosses[0] == nullptr);
    CHECK(!fake_GuiState.boss.present);
    CHECK(!m_Enemy.flags.boss);
    CHECK_EQ_INT(g_AsciiText->boss_markers[0].pending_interrupt, 2);
    CHECK(g_AsciiText->boss_markers[0].pos.x == -999.0f);
    M_TearDownRun();
}

TEST(callbacks_keep_their_subroutines_in_a_practised_last_spell)
{
    M_SetUpRun("callbacks");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_DEATH, 0, 0x0b);
    M_INSTR(0, 0, ECL_OP_SET_DEATH_SUB, 0, 0x00020001);
    M_INSTR(0, 0, ECL_OP_SET_LIFE_CALLBACK, 0, 1, 500, 3);
    M_INSTR(0, 0, ECL_OP_SET_TIME_CALLBACK, 0, 900, 2);
    M_INSTR(0, 0, ECL_OP_SET_DEATH_EFFECTS, 0, 0x000302ff);
    M_INSTR(0, 1, ECL_OP_SET_DEATH, 0, 1);
    M_INSTR(0, 1, ECL_OP_SET_DEATH_SUB, 0, 2);
    M_INSTR(0, 1, ECL_OP_SET_LIFE_CALLBACK, 0, 1, 300, 2);
    M_INSTR(0, 1, ECL_OP_SET_TIME_CALLBACK, 0, 600, 3);
    M_NOARGS(0, 2, ECL_OP_DEATH_SUB_ON_TIMER);
    for (int32_t sub = 1; sub < 4; sub++) {
        EclBuilder_BeginSub(&m_Builder);
        M_NOARGS(sub, 0, ECL_OP_NOP);
    }
    M_Start();
    Timer_Set(&m_Enemy.callbacks.timer, 40);
    M_Frames(1);
    CHECK(m_Enemy.flags.death == ENEMY_DEATH_SURVIVE);
    CHECK_EQ_INT(m_Enemy.script.death_sub, 1);
    CHECK_EQ_INT(m_Enemy.callbacks.life[1], 500);
    CHECK_EQ_INT(m_Enemy.callbacks.life_sub[1], 3);
    CHECK_EQ_INT(m_Enemy.callbacks.time, 900);
    CHECK_EQ_INT(m_Enemy.callbacks.time_sub, 2);
    CHECK_EQ_INT(m_Enemy.callbacks.timer.current, 0);
    CHECK_EQ_INT(m_Enemy.death.effect, -1);
    CHECK_EQ_INT(m_Enemy.death.particle_color, 2);
    Session_SetSpellCardPractice(true);
    Session_SetLastSpell(SESSION_LAST_SPELL_RUNNING);
    M_Frames(1);
    CHECK(m_Enemy.flags.death == ENEMY_DEATH_SURVIVE);
    CHECK_EQ_INT(m_Enemy.script.death_sub, 1);
    CHECK_EQ_INT(m_Enemy.callbacks.life[1], 300);
    CHECK_EQ_INT(m_Enemy.callbacks.life_sub[1], 3);
    CHECK_EQ_INT(m_Enemy.callbacks.time, 600);
    CHECK_EQ_INT(m_Enemy.callbacks.time_sub, 2);
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy.callbacks.time_sub, 1);
    M_TearDownRun();
}

TEST(boss_calls_and_interrupts_reach_the_boss)
{
    M_SetUpRun("call_boss");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_CALL_BOSS, 0, 1, 1);
    M_INSTR(0, 0, ECL_OP_INTERRUPT_BOSS, 0, 1, 3);
    M_INSTR(0, 0, ECL_OP_SET_INTERRUPT, 0, 1, 5);
    EclBuilder_BeginSub(&m_Builder);
    M_NOARGS(1, 0, ECL_OP_NOP);
    M_Start();
    M_InitEnemy(&m_Boss, 0);
    m_Boss.script.current = &m_Boss.script.state;
    m_Boss.script.current_stack = m_Boss.script.stack;
    m_Boss.script.state.pc = 2;
    fake_EnemyPoolState.bosses[1] = &m_Boss;
    M_Frames(1);
    CHECK_EQ_INT(m_Boss.script.state.sub, 1);
    CHECK_EQ_INT(m_Boss.script.state.pc, 0);
    CHECK_EQ_INT(m_Boss.script.stack[0].pc, 3);
    CHECK_EQ_INT(m_Boss.script.depth, 1);
    CHECK_EQ_INT(m_Boss.script.pending_interrupt, 3);
    CHECK_EQ_INT(m_Enemy.script.interrupts[5], 1);
    M_TearDownRun();
}

TEST(last_spell_hits_anywhere_on_the_last_stages)
{
    M_SetUpRun("last_spell");
    EclBuilder_BeginSub(&m_Builder);
    M_NOARGS(0, 0, ECL_OP_START_LAST_SPELL);
    M_NOARGS(0, 1, ECL_OP_START_LAST_SPELL);
    M_Start();
    Session_SetStage(STAGE_6B);
    M_Frames(1);
    CHECK(g_Session->fight.last_spell == SESSION_LAST_SPELL_RUNNING);
    CHECK(g_Session->fight.boss_hit_anywhere);
    CHECK(m_Enemy.flags.halted_by_bomb);
    Session_SetStage(STAGE_5);
    M_Frames(1);
    CHECK(!g_Session->fight.boss_hit_anywhere);
    M_TearDownRun();
}

TEST(turns_take_six_scripts_and_their_anm)
{
    M_SetUpRun("turns");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SET_STAGE_TURNS_FROM, 0, 10);
    M_INSTR(0, 1, ECL_OP_SET_TURNS, 0, 1, 2, 3, 4, 5, 6);
    M_INSTR(0, 1, ECL_OP_START_SPRITE_SCRIPT, 0, 1, (uint32_t)-1);
    M_INSTR(0, 1, ECL_OP_INTERRUPT_SCRIPT, 0, 7);
    M_INSTR(0, 1, ECL_OP_INTERRUPT_SPRITE_SCRIPT, 0, 1, 8);
    M_INSTR(0, 1, ECL_OP_SET_SPRITE_ROTATION, 0, M_F(0.5f));
    M_INSTR(0, 1, ECL_OP_SET_MAIN_SPRITE_OFFSET, 0, 1);
    M_INSTR(0, 1, ECL_OP_SET_DRAW_LIST, 0, ENEMY_DRAW_HIGH);
    M_INSTR(0, 1, ECL_OP_SET_TRAIL, 0, 0x9, 12, 6, 2);
    M_Start();
    m_Enemy.life = 0;
    M_Frames(1);
    CHECK(m_Enemy.flags.use_stage_anm);
    CHECK_EQ_INT(m_Enemy.turns.still, 10);
    CHECK_EQ_INT(m_Enemy.turns.extra, 15);
    CHECK_EQ_INT(m_Enemy.flags.facing, ENEMY_FACING_UNSET);
    M_Frames(1);
    CHECK(!m_Enemy.flags.use_stage_anm);
    CHECK_EQ_INT(m_Enemy.turns.left, 2);
    CHECK_EQ_INT(m_Enemy.turns.still_from_right, 5);
    CHECK_EQ_INT(m_Enemy.vms[1].script_index, -1);
    CHECK_EQ_INT(m_Enemy.vm.pending_interrupt, 7);
    CHECK_EQ_INT(m_Enemy.vms[1].pending_interrupt, 8);
    CHECK(m_Enemy.vm.rotation.z == 0.5f);
    CHECK(m_Enemy.flags.use_main_sprite_offset);
    CHECK_EQ_INT(m_Enemy.draw_list, ENEMY_DRAW_HIGH);
    CHECK_EQ_INT(m_Enemy.trail.flags, 9);
    CHECK_EQ_INT(m_Enemy.trail.count, 12);
    CHECK_EQ_INT(m_Enemy.trail.step, 2);
    M_TearDownRun();
}

TEST(spawns_take_the_variables_absolute_or_relative)
{
    M_SetUpRun("spawns");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(
        0, 0, ECL_OP_SPAWN, 0, 0, M_F(1.0f), M_F(2.0f), M_F(0.0f), 40,
        (uint32_t)-1, 0);
    M_INSTR(
        0, 1, ECL_OP_SPAWN_RELATIVE, 0, 0, M_F(1.0f), M_F(2.0f), M_F(0.0f), 50,
        (uint32_t)-1, 0);
    M_INSTR(
        0, 2, ECL_OP_SPAWN, 0, 0, M_F(1.0f), M_F(2.0f), M_F(0.0f), 60,
        (uint32_t)-1, 0);
    M_Start();
    m_Enemy.move.pos = (VEC3) { 10.0f, 20.0f, 0.0f };
    M_Frames(1);
    CHECK_EQ_INT(fake_Enemy.spawn_count, 1);
    CHECK(fake_Enemy.spawn_pos.x == 1.0f);
    CHECK_EQ_INT(fake_Enemy.spawn_life, 40);
    M_Frames(1);
    CHECK(fake_Enemy.spawn_pos.x == 11.0f);
    CHECK(fake_Enemy.spawn_pos.y == 22.0f);
    m_Enemy.life = 0;
    M_Frames(1);
    CHECK_EQ_INT(fake_Enemy.spawn_count, 2);
    M_TearDownRun();
}

TEST(followers_join_the_leader_with_an_aura)
{
    M_SetUpRun("followers");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(
        0, 0, ECL_OP_SPAWN_FOLLOWER_RELATIVE, 0, 0, M_F(1.0f), M_F(2.0f), 30, 0,
        0);
    M_Start();
    m_Enemy.move.pos = (VEC3) { 10.0f, 20.0f, 0.0f };
    m_Enemy.move.origin = (VEC3) { 5.0f, 5.0f, 0.0f };
    M_Frames(1);
    ENEMY *const child = m_Enemy.followers.next;
    CHECK(child != nullptr);
    CHECK(fake_Enemy.spawn_pos.x == 16.0f);
    CHECK(fake_Enemy.spawn_pos.y == 27.0f);
    CHECK(child->followers.leader == &m_Enemy);
    CHECK(child->followers.prev == &m_Enemy);
    CHECK_EQ_INT(m_Enemy.followers.count, 1);
    CHECK(child->flags.follows_youkai);
    CHECK(!child->flags.shootable);
    CHECK_EQ_INT(child->draw_list, ENEMY_DRAW_HIGH);
    CHECK_EQ_INT(fake_Effect.spawn_count, 1);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, 0x20);
    CHECK(child->attached_effect == &fake_Effect.effects[0]);
    CHECK_EQ_INT(child->attached_effect->vm.pending_interrupt, 1);
    M_TearDownRun();
}

TEST(effects_and_items_spawn_at_the_enemy)
{
    M_SetUpRun("effects_items");
    EclBuilder_BeginSub(&m_Builder);
    M_INSTR(0, 0, ECL_OP_SPAWN_EFFECT, 1 << 2, 4, 2, 10000);
    M_INSTR(
        0, 0, ECL_OP_ADD_ORBIT, 0, 0, M_F(1.0f), M_F(0.0f), M_F(0.0f),
        M_F(32.0f));
    M_INSTR(0, 0, ECL_OP_SET_AURA, 0, 1);
    M_INSTR(0, 0, ECL_OP_DROP_ITEMS, 0, 2);
    M_INSTR(0, 0, ECL_OP_DROP_POINT_ITEMS, 0, 1);
    M_INSTR(0, 0, ECL_OP_DROP_ITEM, 0, ITEM_BIG_POWER);
    M_INSTR(0, 0, ECL_OP_SET_ITEM, 0, 3);
    M_INSTR(0, 0, ECL_OP_SET_ITEM_COUNTS, 0, 4, 5);
    M_Start();
    M_Ints()[0] = (int32_t)0xff112233;
    m_Enemy.move.pos = (VEC3) { 100.0f, 200.0f, 0.0f };
    M_Frames(1);
    CHECK_EQ_INT(fake_Effect.spawn_count, 3);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, 4);
    CHECK_EQ_INT(fake_Effect.spawns[0].count, 2);
    CHECK_EQ_INT(fake_Effect.spawns[0].color, 0xff112233);
    CHECK_EQ_INT(fake_Effect.spawns[1].type, EFFECT_ORBIT);
    CHECK(fake_Effect.effects[1].axis.x == 1.0f);
    CHECK(m_Enemy.orbits.radius == 32.0f);
    CHECK_EQ_INT(m_Enemy.orbits.count, 1);
    CHECK_EQ_INT(fake_Effect.spawns[2].type, 0x21);
    CHECK(m_Enemy.attached_effect == &fake_Effect.effects[2]);
    CHECK_EQ_INT(fake_Item.spawn_count, 4);
    CHECK_EQ_INT(fake_Item.spawns[0].type, ITEM_BIG_POWER);
    CHECK_EQ_INT(fake_Item.spawns[1].type, ITEM_POWER);
    CHECK_EQ_INT(fake_Item.spawns[2].type, ITEM_POINT);
    CHECK(fake_Item.spawns[2].pos.x >= 36.0f);
    CHECK(fake_Item.spawns[2].pos.x < 164.0f);
    CHECK_EQ_INT(fake_Item.spawns[3].type, ITEM_BIG_POWER);
    CHECK(fake_Item.spawns[3].pos.x == 100.0f);
    CHECK_EQ_INT(m_Enemy.death.item, 3);
    CHECK_EQ_INT(m_Enemy.death.point_items, 4);
    CHECK_EQ_INT(m_Enemy.death.power_items, 5);
    M_TearDownRun();
}

TEST(stage_opcodes_reach_their_modules)
{
    M_SetUpRun("stage_opcodes");
    EclBuilder_BeginSub(&m_Builder);
    M_NOARGS(0, 0, ECL_OP_CLEAR_ENEMIES);
    M_INSTR(0, 0, ECL_OP_HOLD_TIMELINE, 0, 1);
    M_INSTR(0, 0, ECL_OP_SET_STAGE_LABEL, 0, 3);
    M_NOARGS(0, 0, ECL_OP_START_CLOCK);
    M_NOARGS(0, 0, ECL_OP_ADVANCE_CLOCK);
    M_NOARGS(0, 0, ECL_OP_HIDE_CLOCK);
    M_INSTR(0, 0, ECL_OP_READ_UNUSED, 0, 5);
    M_Start();
    M_Frames(1);
    CHECK_EQ_INT(fake_Enemy.clear_count, 1);
    CHECK_EQ_INT(fake_Enemy.clear_max_bonus, 8000);
    CHECK(fake_EnemyPoolState.hold_spawns);
    CHECK_EQ_INT(fake_Stage.state.script.label, 3);
    CHECK_EQ_INT(fake_Gui.clock_starts, 1);
    CHECK_EQ_INT(fake_Gui.clock_advances, 1);
    CHECK_EQ_INT(fake_Gui.clock_hides, 1);
    CHECK_EQ_INT(g_Session->night.clock, 1);
    M_TearDownRun();
}

// Loads every script file of the retail game: each stage's, each stage's
// spell card practice file and each Last Word's.
TEST(the_spell_card_opcodes_run_the_spell_card)
{
    M_SetUpRun("spell_card_opcodes");
    const int32_t sub = EclBuilder_BeginSub(&m_Builder);
    const char *const texts[4] = { "Sign", "comment", "", "" };
    EclBuilder_SpellCard(&m_Builder, sub, 0, 2, 7, 500000, texts);
    M_INSTR(sub, 10, ECL_OP_FREEZE_SPELL_BONUS, 0, 1);
    M_INSTR(
        sub, 10, ECL_OP_SET_SPELL_CIRCLE, 0, 0, M_F(1.0f), M_F(2.0f),
        M_F(3.0f));
    M_INSTR(sub, 10, ECL_OP_SET_KEEP_SPELL_CARD, 0, 1);
    M_NOARGS(sub, 20, ECL_OP_END_SPELL_CARD);
    M_Start();
    M_Frames(1);
    CHECK_EQ_INT(fake_SpellCard.start_count, 1);
    CHECK_EQ_INT(g_SpellCard->card, 7);
    CHECK_EQ_INT((int32_t)g_SpellCard->bonus, 500000);
    CHECK_EQ_STR(g_SpellCard->name, "Sign");
    CHECK(g_SpellCard->enemy == &m_Enemy);
    M_Frames(10);
    CHECK(g_SpellCard->bonus_frozen);
    CHECK(fake_SpellCard.effect_pos.y == 2.0f);
    CHECK(m_Enemy.flags.keep_spell_card);
    CHECK_EQ_INT(fake_SpellCard.keep_bonus_count, 1);
    M_Frames(10);
    CHECK_EQ_INT(fake_SpellCard.end_count, 1);
    M_TearDownRun();
}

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
