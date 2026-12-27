#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/fakes/fake.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/data.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/session.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

#define M_VAR 0x1 // operand 0 is a variable

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static uint8_t m_Bytes[8192] = {};
static char *m_Directory = nullptr;
static ENEMY m_Enemy = {};

static TH10_ECL_INSTR M_Op(const int16_t opcode)
{
    return (TH10_ECL_INSTR) { .opcode = opcode };
}

static TH10_ECL_INSTR M_Int(const int16_t opcode, const int32_t value)
{
    return (TH10_ECL_INSTR) {
        .opcode = opcode,
        .arg_count = 1,
        .word_count = 1,
        .words = { { value } },
    };
}

static TH10_ECL_INSTR M_Float(const int16_t opcode, const float value)
{
    TH10_ECL_INSTR instr = {
        .opcode = opcode,
        .arg_count = 1,
        .word_count = 1,
    };
    instr.words[0].f = value;
    return instr;
}

static TH10_ECL_INSTR M_Floats(
    const int16_t opcode, const float *const values, const int32_t count)
{
    TH10_ECL_INSTR instr = {
        .opcode = opcode,
        .arg_count = (uint8_t)count,
        .word_count = count,
    };
    for (int32_t i = 0; i < count; i++) {
        instr.words[i].f = values[i];
    }
    return instr;
}

// Returns opcode with variable var as operand 0.
static TH10_ECL_INSTR M_Var(const int16_t opcode, const int32_t var)
{
    TH10_ECL_INSTR instr = M_Int(opcode, var);
    instr.param_mask = M_VAR;
    return instr;
}

static TH10_ECL_INSTR M_FloatVar(const int16_t opcode, const int32_t var)
{
    TH10_ECL_INSTR instr = M_Float(opcode, (float)var);
    instr.param_mask = M_VAR;
    return instr;
}

static TH10_ECL_INSTR M_Jump(
    const int16_t opcode, const int32_t time, const int32_t to,
    const int32_t jump_time)
{
    return (TH10_ECL_INSTR) {
        .time = time,
        .opcode = opcode,
        .arg_count = 2,
        .word_count = 2,
        .words = { { to }, { jump_time } },
    };
}

static TH10_ECL_INSTR M_Call(const int16_t opcode, const char *const name)
{
    TH10_ECL_INSTR instr = { .opcode = opcode, .arg_count = 1 };
    instr.word_count = Th10Ecl_PutName(instr.words, name);
    return instr;
}

// Adds an argument record to a call: from and to are 'i' or 'f'.
static void M_AddArg(
    TH10_ECL_INSTR *const instr, const char from, const char to,
    const ECL_ARG value)
{
    instr->words[instr->word_count++].i = from | to << 8;
    instr->words[instr->word_count++] = value;
    instr->arg_count++;
}

static void M_Run(
    const char *const case_name, const TH10_ECL_SUB *const subs,
    const int32_t count, const uint8_t rank)
{
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    Th10Data_WriteFile(
        m_Directory, "stage01.ecl", m_Bytes,
        Th10Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, count));
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(EnemyEcl_Load(1), LOG_LEVEL_ERROR));
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    EnemyEcl_Start(&m_Enemy.script, EnemyEcl_FindSub("main"), rank);
}

static void M_Teardown(void)
{
    EnemyEcl_FreeChildren(&m_Enemy.script);
    EnemyEcl_Free();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

// Runs a wait by difficulty of 1 to 4 frames, then counts the frames until
// the script ends.
static int32_t M_WaitFrames(
    const char *const case_name, const int32_t difficulty)
{
    TH10_ECL_INSTR wait = M_Op(ECL_OP_WAIT_BY_DIFFICULTY);
    for (int32_t i = 0; i < 4; i++) {
        wait.words[i].i = i + 1;
    }
    wait.arg_count = 4;
    wait.word_count = 4;
    const TH10_ECL_INSTR main[] = { wait, M_Op(ECL_OP_DELETE) };
    const TH10_ECL_SUB subs[] = { { "main", main, 2 } };
    Session_Reset();
    Session_SetDifficulty(difficulty);
    GameTime_Resume();
    M_Run(case_name, subs, 1, 1);
    int32_t frames = 0;
    while (EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE) {
        frames++;
    }
    M_Teardown();
    Session_Reset();
    return frames;
}

TEST(pops_the_right_operand_first)
{
    const TH10_ECL_INSTR main[] = {
        M_Int(ECL_OP_PUSH_INT, 7),
        M_Int(ECL_OP_PUSH_INT, 3),
        M_Op(ECL_OP_SUB_INT),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_Float(ECL_OP_PUSH_FLOAT, 1.5f),
        M_Int(ECL_OP_PUSH_INT, 2),
        M_Op(ECL_OP_MUL_FLOAT),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F0),
        M_Float(ECL_OP_PUSH_FLOAT, 2.5f),
        M_Float(ECL_OP_PUSH_FLOAT, 1.0f),
        M_Op(ECL_OP_GREATER_FLOAT),
        // An int comparison result pops into a float variable as 1.
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F1),
        M_Float(ECL_OP_PUSH_FLOAT, 2.9f),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I1),
        M_Int(ECL_OP_WAIT, 1000),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 16 } };
    M_Run("arithmetic", subs, 1, 1);
    CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 4);
    CHECK(m_Enemy.float_vars[0] == 3.0f);
    CHECK(m_Enemy.float_vars[1] == 1.0f);
    CHECK_EQ_INT(m_Enemy.int_vars[1], 2);
    CHECK_EQ_INT(m_Enemy.script.root.stack.sp, 0);
    M_Teardown();
}

TEST(runs_a_loop_a_frame_at_a_time)
{
    const TH10_ECL_INSTR main[] = {
        M_Int(ECL_OP_STACK_ALLOC, 4),
        M_Int(ECL_OP_PUSH_INT, 3),
        M_Var(ECL_OP_POP_INT, 0),
        M_Var(ECL_OP_DECREMENT, 0),
        M_Jump(ECL_OP_JUMP_ZERO, 0, 6, 0),
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_I0),
        M_Int(ECL_OP_PUSH_INT, 1),
        M_Op(ECL_OP_ADD_INT),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_Jump(ECL_OP_JUMP, 1, -6, 0),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 11 } };
    M_Run("loop", subs, 1, 1);
    for (int32_t frame = 1; frame <= 3; frame++) {
        CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
        CHECK_EQ_INT(m_Enemy.int_vars[0], frame);
    }
    CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_DELETE);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 3);
    M_Teardown();
}

TEST(calls_with_arguments_and_returns)
{
    TH10_ECL_INSTR call = M_Call(ECL_OP_CALL, "callee");
    M_AddArg(&call, 'i', 'i', (ECL_ARG) { .i = 5 });
    M_AddArg(&call, 'i', 'f', (ECL_ARG) { .i = 2 });
    const TH10_ECL_INSTR main[] = {
        M_Int(ECL_OP_STACK_ALLOC, 4), call,
        M_Int(ECL_OP_PUSH_INT, 1),    M_Var(ECL_OP_POP_INT, ECL_VAR_I1),
        M_Op(ECL_OP_RETURN),
    };
    const TH10_ECL_INSTR callee[] = {
        M_Int(ECL_OP_STACK_ALLOC, 8),
        M_Var(ECL_OP_PUSH_INT, 0),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_FloatVar(ECL_OP_PUSH_FLOAT, 4),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F0),
        { .time = 1, .opcode = ECL_OP_RETURN },
    };
    // The first file's subs go in the table in their order, sorted.
    const TH10_ECL_SUB subs[] = {
        { "callee", callee, 6 },
        { "main", main, 5 },
    };
    M_Run("call", subs, 2, 1);
    CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 5);
    CHECK(m_Enemy.float_vars[0] == 2.0f);
    CHECK_EQ_INT(m_Enemy.int_vars[1], 0);
    // The callee returns a frame later to the time of the caller, which
    // goes on. The caller's own return ends it.
    CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_DELETE);
    CHECK_EQ_INT(m_Enemy.int_vars[1], 1);
    M_Teardown();
}

TEST(waits_for_good_after_the_last_sub)
{
    const TH10_ECL_INSTR main[] = { M_Int(ECL_OP_WAIT, 1) };
    const TH10_ECL_SUB subs[] = { { "main", main, 1 } };
    M_Run("off_the_last_sub", subs, 1, 1);
    for (int32_t frame = 0; frame < 60; frame++) {
        CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
    }
    M_Teardown();
}

TEST(waits_for_good_instead_of_running_the_next_sub)
{
    const TH10_ECL_INSTR main[] = { M_Int(ECL_OP_WAIT, 1) };
    const TH10_ECL_INSTR next[] = {
        M_Int(ECL_OP_PUSH_INT, 5),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 1 }, { "next", next, 3 } };
    M_Run("off_a_sub", subs, 2, 1);
    for (int32_t frame = 0; frame < 60; frame++) {
        CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
    }
    CHECK_EQ_INT(m_Enemy.int_vars[0], 0);
    M_Teardown();
}

TEST(runs_only_the_instructions_of_its_rank)
{
    TH10_ECL_INSTR main[] = {
        M_Int(ECL_OP_PUSH_INT, 5), M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_Int(ECL_OP_PUSH_INT, 7), M_Var(ECL_OP_POP_INT, ECL_VAR_I1),
        M_Int(ECL_OP_WAIT, 1000),  M_Op(ECL_OP_DELETE),
    };
    main[0].rank_mask = main[1].rank_mask = 0x02;
    main[2].rank_mask = main[3].rank_mask = 0x01;
    const TH10_ECL_SUB subs[] = { { "main", main, 6 } };
    M_Run("rank_1", subs, 1, 0x01);
    EnemyEcl_RunEnemy(&m_Enemy);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 0);
    CHECK_EQ_INT(m_Enemy.int_vars[1], 7);
    M_Teardown();
    M_Run("rank_2", subs, 1, 0x02);
    EnemyEcl_RunEnemy(&m_Enemy);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 5);
    CHECK_EQ_INT(m_Enemy.int_vars[1], 0);
    M_Teardown();
}

TEST(runs_children_from_the_next_frame_until_killed)
{
    TH10_ECL_INSTR spawn = M_Call(ECL_OP_SPAWN_CHILD_ID, "child");
    spawn.words[spawn.word_count++].i = 3;
    spawn.arg_count = 2;
    TH10_ECL_INSTR main[] = {
        spawn,
        M_Int(ECL_OP_KILL_CHILD, 3),
        M_Int(ECL_OP_WAIT, 1000),
        M_Op(ECL_OP_DELETE),
    };
    main[1].time = 2;
    main[2].time = 2;
    const TH10_ECL_INSTR child[] = {
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_I0),
        M_Int(ECL_OP_PUSH_INT, 1),
        M_Op(ECL_OP_ADD_INT),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_Jump(ECL_OP_JUMP, 1, -4, 0),
    };
    const TH10_ECL_SUB subs[] = { { "child", child, 5 }, { "main", main, 4 } };
    M_Run("children", subs, 2, 1);
    EnemyEcl_RunEnemy(&m_Enemy);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 0);
    CHECK(m_Enemy.script.root.next != nullptr);
    CHECK_EQ_INT(m_Enemy.script.root.next->id, 3);
    CHECK_EQ_INT(m_Enemy.script.root.next->rank, 1);
    EnemyEcl_RunEnemy(&m_Enemy);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 1);
    // The kill ends the child before it runs, and frees it.
    EnemyEcl_RunEnemy(&m_Enemy);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 1);
    CHECK(m_Enemy.script.root.next == nullptr);
    M_Teardown();
}

TEST(a_kill_of_child_0_leaves_the_root_running)
{
    const TH10_ECL_INSTR main[] = {
        M_Int(ECL_OP_KILL_CHILD, 0),
        M_Int(ECL_OP_PUSH_INT, 5),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_Int(ECL_OP_WAIT, 1000),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 5 } };
    M_Run("kill_child_0", subs, 1, 1);
    CHECK_EQ_INT(m_Enemy.script.root.id, -1);
    CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 5);
    M_Teardown();
}

TEST(runs_the_vector_opcodes)
{
    TH10_ECL_INSTR length = {
        .opcode = ECL_OP_LENGTH_SQUARED,
        .param_mask = M_VAR,
        .arg_count = 3,
        .word_count = 3,
    };
    length.words[0].f = (float)ECL_VAR_F0;
    length.words[1].f = 3.0f;
    length.words[2].f = 4.0f;
    TH10_ECL_INSTR angle = {
        .opcode = ECL_OP_ANGLE,
        .param_mask = M_VAR,
        .arg_count = 4,
        .word_count = 4,
    };
    angle.words[0].f = (float)ECL_VAR_F1;
    // From operands 0 and 1 to 2 and 3, where operand 0 reads the
    // variable that the result goes to.
    angle.words[1].f = 1.0f;
    angle.words[2].f = 0.0f;
    angle.words[3].f = 3.0f;
    const TH10_ECL_INSTR main[] = {
        length,
        angle,
        M_Float(ECL_OP_PUSH_FLOAT, 1.0f),
        M_Op(ECL_OP_NEGATE_FLOAT),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F2),
        M_Int(ECL_OP_WAIT, 1000),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 7 } };
    M_Run("vectors", subs, 1, 1);
    EnemyEcl_RunEnemy(&m_Enemy);
    CHECK(m_Enemy.float_vars[0] == 25.0f);
    CHECK(m_Enemy.float_vars[1] > 1.5707f && m_Enemy.float_vars[1] < 1.5709f);
    // The negation negates the word as an int.
    int32_t word = 0;
    memcpy(&word, &m_Enemy.float_vars[2], sizeof(word));
    CHECK_EQ_INT(word, -0x3F800000);
    M_Teardown();
}

TEST(reads_the_enemy_variables_as_ints_and_floats)
{
    const TH10_ECL_INSTR main[] = {
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_X),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_X_2),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F0),
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_ABS_Y),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I1),
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_I2),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F1),
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_F3),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I2),
        // A negative id that names no variable reads as 0.
        M_Var(ECL_OP_PUSH_INT, -5000),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I3),
        M_Int(ECL_OP_WAIT, 1000),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 14 } };
    M_Run("vars", subs, 1, 1);
    m_Enemy.final.pos.x = 12.75f;
    m_Enemy.abs.pos.y = -3.5f;
    m_Enemy.int_vars[2] = 7;
    m_Enemy.int_vars[3] = 99;
    m_Enemy.float_vars[3] = -2.75f;
    CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 12);
    CHECK(m_Enemy.float_vars[0] == 12.75f);
    CHECK_EQ_INT(m_Enemy.int_vars[1], -3);
    CHECK(m_Enemy.float_vars[1] == 7.0f);
    CHECK_EQ_INT(m_Enemy.int_vars[2], -2);
    CHECK_EQ_INT(m_Enemy.int_vars[3], 0);
    M_Teardown();
}

TEST(reads_the_random_variables_in_their_ranges)
{
    const TH10_ECL_INSTR main[] = {
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_RANDOM_UNIT),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F0),
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_RANDOM_SIGNED),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F1),
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_RANDOM_ANGLE),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F2),
        // The random angle reads as 0 for an int.
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_RANDOM_ANGLE),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_Int(ECL_OP_WAIT, 1000),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 10 } };
    M_Run("random_vars", subs, 1, 1);
    m_Enemy.int_vars[0] = 99;
    const int32_t game = g_Random->generated;
    const int32_t effect = g_EffectRandom->generated;
    for (int32_t i = 0; i < 64; i++) {
        m_Enemy.script.root.pc = 0;
        m_Enemy.script.root.time = 0.0f;
        CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
        CHECK(m_Enemy.float_vars[0] >= 0.0f && m_Enemy.float_vars[0] <= 1.0f);
        CHECK(m_Enemy.float_vars[1] >= -1.0f && m_Enemy.float_vars[1] <= 1.0f);
        CHECK(
            m_Enemy.float_vars[2] >= -MATH_PI
            && m_Enemy.float_vars[2] <= MATH_PI);
        CHECK_EQ_INT(m_Enemy.int_vars[0], 0);
    }
    // They draw from the game's generator, two steps each.
    CHECK_EQ_INT(g_Random->generated, game + 64 * 6);
    CHECK_EQ_INT(g_EffectRandom->generated, effect);
    M_Teardown();
}

// Clears the fake player and puts it at pos.
static void M_PlacePlayer(const VEC3 pos)
{
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Player, 0, sizeof(fake_Player));
    fake_PlayerState.pos = pos;
}

static bool M_SameVec(const VEC3 a, const VEC3 b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

TEST(reads_the_player_position_and_the_rank)
{
    const TH10_ECL_INSTR main[] = {
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_PLAYER_X),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_PLAYER_Y_2),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I1),
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_PLAYER_Y),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F0),
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_PLAYER_X_2),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F1),
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_RANK),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I2),
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_RANK),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F2),
        M_Int(ECL_OP_WAIT, 1000),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 14 } };
    Session_Reset();
    Session_AddRank(-37);
    M_PlacePlayer((VEC3) { 30.5f, 40.25f, 0.0f });
    M_Run("player_vars", subs, 1, 1);
    CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Enemy.int_vars[0], 30);
    CHECK_EQ_INT(m_Enemy.int_vars[1], 40);
    CHECK(m_Enemy.float_vars[0] == 40.25f);
    CHECK(m_Enemy.float_vars[1] == 30.5f);
    CHECK_EQ_INT(m_Enemy.int_vars[2], -37);
    CHECK(m_Enemy.float_vars[2] == -37.0f);
    M_Teardown();
    Session_Reset();
}

TEST(reads_the_angles_to_the_player)
{
    const TH10_ECL_INSTR main[] = {
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_PLAYER_ANGLE),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F0),
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_PLAYER_ANGLE_ABS),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F1),
        M_FloatVar(ECL_OP_PUSH_FLOAT, ECL_VAR_PLAYER_ANGLE_REL),
        M_FloatVar(ECL_OP_POP_FLOAT, ECL_VAR_F2),
        // The angles read as 0 for an int.
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_PLAYER_ANGLE),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I0),
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_PLAYER_ANGLE_ABS),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I1),
        M_Var(ECL_OP_PUSH_INT, ECL_VAR_PLAYER_ANGLE_REL),
        M_Var(ECL_OP_POP_INT, ECL_VAR_I2),
        M_Int(ECL_OP_WAIT, 1000),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 14 } };
    const VEC3 final = { 1.0f, 2.0f, 0.0f };
    const VEC3 abs = { 3.0f, 4.0f, 0.0f };
    const VEC3 rel = { 5.0f, 6.0f, 0.0f };
    M_PlacePlayer((VEC3) {});
    fake_Player.angle = 1.25f;
    M_Run("player_angles", subs, 1, 1);
    m_Enemy.final.pos = final;
    m_Enemy.abs.pos = abs;
    m_Enemy.rel.pos = rel;
    for (int32_t i = 0; i < 3; i++) {
        m_Enemy.int_vars[i] = 99;
    }
    CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(fake_Player.angle_tests, 3);
    CHECK(M_SameVec(fake_Player.angle_from[0], final));
    CHECK(M_SameVec(fake_Player.angle_from[1], abs));
    CHECK(M_SameVec(fake_Player.angle_from[2], rel));
    for (int32_t i = 0; i < 3; i++) {
        CHECK(m_Enemy.float_vars[i] == 1.25f);
        CHECK_EQ_INT(m_Enemy.int_vars[i], 0);
    }
    M_Teardown();
}

TEST(moves_its_motions)
{
    const TH10_ECL_INSTR main[] = {
        M_Floats(ECL_OP_MOVE_POS_ABS, (const float[]) { 10.0f, 20.0f }, 2),
        // An operand at or below -999999 leaves its component.
        M_Floats(ECL_OP_MOVE_POS_REL, (const float[]) { -999999.0f, 5.0f }, 2),
        M_Floats(ECL_OP_MOVE_ADD_ABS, (const float[]) { 1.0f, 2.0f, 3.0f }, 3),
        M_Floats(ECL_OP_MOVE_VEL_ABS, (const float[]) { 0.0f, 3.0f }, 2),
        M_Int(ECL_OP_WAIT, 1000),
        M_Op(ECL_OP_DELETE),
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 6 } };
    M_Run("move", subs, 1, 1);
    m_Enemy.rel.pos.x = 4.0f;
    m_Enemy.abs.orbit = true;
    m_Enemy.flags |= ENEMY_FLAG_MIRRORED;
    CHECK_EQ_INT(EnemyEcl_RunEnemy(&m_Enemy), ECL_RUN_CONTINUE);
    CHECK(m_Enemy.rel.pos.x == 4.0f && m_Enemy.rel.pos.y == 5.0f);
    // MOVE_POS moves final at once; MOVE_ADD leaves it to the next frame.
    CHECK(m_Enemy.final.pos.x == 14.0f && m_Enemy.final.pos.y == 25.0f);
    CHECK(m_Enemy.abs.pos.x == 11.0f && m_Enemy.abs.pos.y == 22.0f);
    CHECK(m_Enemy.abs.pos.z == 3.0f);
    // A mirrored enemy's angle 0 turns to pi.
    CHECK(fabsf(fabsf(m_Enemy.abs.angle) - MATH_PI) < 1e-6f);
    CHECK(m_Enemy.abs.speed == 3.0f);
    CHECK(!m_Enemy.abs.orbit);
    M_Teardown();
}

TEST(waits_by_difficulty)
{
    CHECK_EQ_INT(M_WaitFrames("wait_easy", DIFFICULTY_EASY), 1);
    CHECK_EQ_INT(M_WaitFrames("wait_hard", DIFFICULTY_HARD), 3);
    CHECK_EQ_INT(M_WaitFrames("wait_extra", DIFFICULTY_EXTRA), 4);
}
