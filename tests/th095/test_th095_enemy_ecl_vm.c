#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_ecl_builder.h"
#include "th095/enemy/ecl/file.h"
#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"

#include "core/base/memory.h"
#include "core/math/common.h"

#include <string.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory = nullptr;
static ENEMY m_Enemy = {};

// Writes b as test.ecl, loads it and starts m_Enemy on its subroutine 0
// with life 1.
static void M_Start(const char *const name, const ECL_BUILDER *const b)
{
    m_Directory = TestDir_Prepare(name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    EclBuilder_WriteFile(b, m_Directory, "test.ecl");
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyEcl_Load("test.ecl"), LOG_LEVEL_ERROR));
    GameTime_Resume();
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    EnemyEcl_Init(&m_Enemy.script);
    m_Enemy.life = 1;
    m_Enemy.scripts.left = -1;
    EnemyEcl_StartSub(&m_Enemy.script.main, 0);
}

static void M_Stop(void)
{
    EnemyEcl_FreeThreads(&m_Enemy.script);
    EnemyEcl_ResetCallArgs();
    EnemyEcl_Free();
    Th095Data_Unmount();
    Mem_Free(m_Directory);
}

static const ECL_VARS *M_Vars(void)
{
    return &m_Enemy.script.main.vars;
}

TEST(the_variable_opcodes_set_and_combine_ints_and_floats)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t f0 = EclBuilder_Float((float)ECL_VAR_FLOAT_0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0, 7);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_ADD_INT, 3, ECL_VAR_INT_0 + 1, ECL_VAR_INT_0, 5);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_MUL_ASSIGN_INT, 1, ECL_VAR_INT_0 + 1, 2);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_DECREMENT, 1, ECL_VAR_INT_0);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_FLOAT, 1, f0, EclBuilder_Float(1.5f));
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SUB_ASSIGN_FLOAT, 1, f0, EclBuilder_Float(0.25f));
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_DELETE, 0, 0);
    M_Start("vars", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK_EQ_INT(M_Vars()->ints[0], 6);
    CHECK_EQ_INT(M_Vars()->ints[1], 24);
    CHECK(M_Vars()->floats[0] == 1.25f);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}

TEST(normalize_angle_wraps_up_to_34_turns)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t f0 = EclBuilder_Float((float)ECL_VAR_FLOAT_0);
    const uint32_t f1 = EclBuilder_Float((float)ECL_VAR_FLOAT_0 + 1);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_FLOAT, 1, f0, EclBuilder_Float(200.0f));
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_NORMALIZE_ANGLE, 1, f0);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_FLOAT, 1, f1, EclBuilder_Float(300.0f));
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_NORMALIZE_ANGLE, 1, f1);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_DELETE, 0, 0);
    M_Start("normalize_angle", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    float wrapped = 200.0f;
    while (wrapped > MATH_PI) {
        wrapped -= MATH_TWO_PI;
    }
    CHECK(M_Vars()->floats[0] == wrapped);
    float stopped = 300.0f;
    for (int32_t i = 0; i < 34; i++) {
        stopped -= MATH_TWO_PI;
    }
    CHECK(M_Vars()->floats[1] == stopped);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}

TEST(loops_and_jumps_run_within_one_frame)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0 + 1, 3);
    const int32_t top =
        ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_INCREMENT, 1, ECL_VAR_INT_0);
    const int32_t loop = (int32_t)b.sub_lengths[sub];
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_LOOP, 4, 0, (uint32_t)(top - loop),
        ECL_VAR_INT_0 + 1);
    // Each jump skips the SET_INT after it, 20 bytes long.
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_JUMP_LESS_INT, 0, 1, 2, 0, 28 + 20);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0, 99);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_JUMP, 0, 0, 20 + 20);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0, 98);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_JUMP_GREATER_INT, 0, 1, 2, 0, 28 + 20);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0 + 2, 1);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_DELETE, 0, 0);
    M_Start("jumps", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK_EQ_INT(M_Vars()->ints[0], 3);
    CHECK_EQ_INT(M_Vars()->ints[1], 0);
    CHECK_EQ_INT(M_Vars()->ints[2], 1);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}

TEST(a_wait_holds_the_time_for_its_frames)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_WAIT, 0, 3);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_SET_INT, 1, ECL_VAR_INT_0, 1);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_DELETE, 0, 0);
    M_Start("wait", &b);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    }
    CHECK_EQ_INT(M_Vars()->ints[0], 0);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK_EQ_INT(M_Vars()->ints[0], 1);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}

TEST(a_call_hands_on_its_arguments_and_the_return_restores_the_caller)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    const int32_t called = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0, 2);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SET_INT, 1, ECL_VAR_CALL_INT_0, 4);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_CALL, 0, (uint32_t)called);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_INCREMENT, 1, ECL_VAR_INT_0);
    ECL_BUILDER_INSTR(&b, main, 1, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, called, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0, 9);
    ECL_BUILDER_INSTR(
        &b, called, 0, ECL_OP_ADD_INT, 3, ECL_VAR_LIFE, ECL_VAR_ARG_INT_0, 1);
    ECL_BUILDER_INSTR(&b, called, 0, ECL_OP_RETURN, 0, 0);
    M_Start("call", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Enemy.life, 5);
    CHECK_EQ_INT(M_Vars()->ints[0], 3);
    CHECK_EQ_INT(m_Enemy.script.main.sub, main);
    CHECK_EQ_INT(m_Enemy.script.main_depth, 0);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}

TEST(a_thread_runs_beside_the_main_context_until_it_returns)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    const int32_t thread = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_START_THREAD, 0, 0, (uint32_t)thread);
    ECL_BUILDER_INSTR(&b, main, 3, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, thread, 1, ECL_OP_SET_INT, 1, ECL_VAR_LIFE, 8);
    ECL_BUILDER_INSTR(&b, thread, 1, ECL_OP_RETURN, 0, 0);
    M_Start("thread", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK(m_Enemy.script.threads[0] != nullptr);
    CHECK_EQ_INT(m_Enemy.life, 1);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Enemy.life, 8);
    CHECK(m_Enemy.script.threads[0] == nullptr);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}
