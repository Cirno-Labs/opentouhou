#include "tests/test.h"
#include "tests/th09/th09_ecl_builder.h"
#include "tests/th09/th09_ecl_setup.h"
#include "th09/bullet_pool.h"
#include "th09/enemy.h"
#include "th09/enemy/ecl/vars.h"
#include "th09/player.h"
#include "th09/session.h"
#include "th09/sound.h"
#include "th09/stage.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#define M_ENEMY (&g_EclSetupEnemy)
#define M_C (&g_EclSetupCharacter)
#define M_INSTR ECL_INSTR
#define M_NOARGS ECL_NOARGS
#define M_F ECL_F

static ENEMY *m_Enemy;

static bool M_Loads(void)
{
    EclSetup_WriteFiles();
    return Result_Log(EnemyEcl_Load(SIDE_P1), LOG_LEVEL_INFO);
}

// Clears both builders and gives each count empty subroutines.
static void M_Restart(const int32_t enemy_subs, const int32_t character_subs)
{
    EclBuilder_Init(M_ENEMY);
    EclBuilder_Init(M_C);
    for (int32_t i = 0; i < enemy_subs; i++) {
        EclBuilder_BeginSub(M_ENEMY);
    }
    for (int32_t i = 0; i < character_subs; i++) {
        EclBuilder_BeginSub(M_C);
    }
}

// Registers everything and spawns m_Enemy on subroutine 0 of file.
static void M_Start(const ECL_FILE file)
{
    EclSetup_Register();
    m_Enemy = EclSetup_Spawn(file, 0, (VEC3) { 10.0f, 100.0f, 0.0f }, false);
    CHECK(m_Enemy->flags.active);
}

static void M_Frames(const int32_t count)
{
    EclSetup_Frames(m_Enemy, count);
}

static int32_t *M_Ints(void)
{
    return m_Enemy->script.state.vars.ints;
}

static float *M_Floats(void)
{
    return m_Enemy->script.state.vars.floats;
}

// Points word index of the jump at offset in sub of b to the instruction
// at target.
static void M_Target(
    ECL_BUILDER *const b, const int32_t sub, const int32_t offset,
    const int32_t index, const int32_t target)
{
    EclBuilder_SetArg(b, sub, offset, index, (uint32_t)(target - offset));
}

static bool M_Near(const float a, const float b)
{
    return Math_Abs(a - b) < 0.0001f;
}

// Counts the bullets in play of SIDE_P1's script set.
static int32_t M_CountBullets(void)
{
    int32_t count = 0;
    for (int32_t i = BULLET_ATTACK_COUNT; i < BULLET_COUNT; i++) {
        if (g_BulletPools[SIDE_P1].bullets[i].state != BULLET_FREE) {
            count++;
        }
    }
    return count;
}

// Tells whether sound is in the sound queue.
static bool M_Queued(const int32_t sound)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        if (g_SoundEvents->queue[i] == sound) {
            return true;
        }
    }
    return false;
}

TEST(load_reads_enemy_ecl_and_the_other_sides_character_file)
{
    EclSetup_Prepare("load");
    Session_SetCharacter(SIDE_P2, CHARACTER_MARISA);
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x1, 10000, 7);
    EclBuilder_Instr(
        M_ENEMY, sub, 3, ECL_OP_WAIT, 0x06, 0, (const uint32_t[]) { 2 }, 1);
    EclBuilder_BeginSub(M_C);
    EclBuilder_BeginSub(M_C);
    EclSetup_WriteFiles();
    // Reimu's file, which only SIDE_P2 loads, has no subroutine.
    EclBuilder_Init(M_C);
    EclSetup_WriteCharacter(CHARACTER_REIMU);
    CHECK(Result_Log(EnemyEcl_Load(SIDE_P1), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyEcl_Load(SIDE_P2), LOG_LEVEL_ERROR));

    CHECK(EnemyEcl_IsSub(SIDE_P1, ECL_FILE_ENEMY, 0));
    CHECK(!EnemyEcl_IsSub(SIDE_P1, ECL_FILE_ENEMY, 1));
    CHECK(EnemyEcl_IsSub(SIDE_P1, ECL_FILE_CHARACTER, 1));
    CHECK(!EnemyEcl_IsSub(SIDE_P2, ECL_FILE_CHARACTER, 0));
    const ECL_INSTR *const set =
        EnemyEcl_GetInstr(SIDE_P1, ECL_FILE_ENEMY, 0, 0);
    CHECK_EQ_INT(set->opcode, ECL_OP_SET_INT);
    CHECK_EQ_INT(set->param_mask, 0x1);
    CHECK_EQ_INT(set->args[1].i, 7);
    const ECL_INSTR *const wait =
        EnemyEcl_GetInstr(SIDE_P1, ECL_FILE_ENEMY, 0, 1);
    CHECK_EQ_INT(wait->time, 3);
    CHECK_EQ_INT(wait->difficulty_mask, 0x06);
    CHECK_EQ_INT(EnemyEcl_GetInstr(SIDE_P1, ECL_FILE_ENEMY, 0, 2)->time, -1);
    EclSetup_Teardown();
}

TEST(load_rejects_what_the_game_does_not_have)
{
    EclSetup_Prepare("reject");
    M_Restart(1, 1);
    CHECK(M_Loads());
    // An opcode outside the list, and one too short for its opcode.
    M_INSTR(M_ENEMY, 0, 0, 83, 0, 0);
    CHECK(!M_Loads());
    M_Restart(1, 1);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_SET_INT, 0, 10000);
    CHECK(!M_Loads());
    // A jump into the middle of an instruction.
    M_Restart(1, 1);
    const int32_t jump = M_INSTR(M_ENEMY, 0, 0, ECL_OP_JUMP, 0, 0, 0);
    M_Target(M_ENEMY, 0, jump, 1, 4);
    CHECK(!M_Loads());
    // A call to a subroutine the file lacks.
    M_Restart(1, 1);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_CALL, 0, 1);
    CHECK(!M_Loads());
    // Spawns name the character's file, even in enemy.ecl.
    M_Restart(2, 1);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_SPAWN, 0, 1, 0, 0, 0, 1, 0, 0);
    CHECK(!M_Loads());
    // Interrupts and threads name enemy.ecl, even in the character's file.
    M_Restart(1, 2);
    M_INSTR(M_C, 0, 0, ECL_OP_SET_INTERRUPT, 0, 1, 0);
    CHECK(!M_Loads());
    M_Restart(1, 2);
    M_INSTR(M_C, 0, 0, ECL_OP_START_THREAD, 0, 0, 1);
    CHECK(!M_Loads());
    M_Restart(2, 1);
    M_INSTR(M_C, 0, 0, ECL_OP_START_THREAD, 0, 0, 1);
    CHECK(M_Loads());
    EclSetup_Teardown();
}

TEST(variables_name_the_context_the_enemy_and_its_values)
{
    EclSetup_Prepare("vars");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x1, 10000, 7);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x1, 10008, 8);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_ADD_INT, 0x7, 10001, 10000, 10008);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_FLOAT, 0x1, M_F(10016.0f), M_F(1.5f));
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_MUL_FLOAT, 0x3, M_F(10017.0f), M_F(10016.0f),
        M_F(4.0f));
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SUB_ASSIGN_INT, 0x1, 10001, 20);
    // An int read of a float variable truncates it.
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x3, 10002, 10017);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x3, 10003, 10051);
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_SET_FLOAT, 0x3, M_F(10018.0f), M_F(10045.0f));
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_SET_FLOAT, 0x3, M_F(10019.0f), M_F(10042.0f));
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x3, 10004, 10101);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x3, 10005, 10040);
    // A store to 10042 moves the enemy.
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_FLOAT, 0x1, M_F(10042.0f), M_F(-3.0f));
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_INCREMENT, 0x1, 10000);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_DECREMENT, 0x1, 10008);
    Session_SetDifficulty(2);
    M_Start(ECL_FILE_ENEMY);
    CHECK_EQ_INT(M_Ints()[1], -5);
    CHECK_EQ_INT(m_Enemy->script.ints[0], 8);
    CHECK(M_Floats()[1] == 6.0f);
    CHECK_EQ_INT(M_Ints()[2], 6);
    CHECK_EQ_INT(M_Ints()[3], m_Enemy->life);
    CHECK(M_Floats()[2] == g_Players[SIDE_P1].pos.x);
    CHECK(M_Floats()[3] == 10.0f);
    CHECK_EQ_INT(M_Ints()[4], g_Players[SIDE_P2].state.level);
    CHECK_EQ_INT(M_Ints()[5], 2);
    M_Frames(1);
    CHECK(m_Enemy->move.pos.x == -3.0f);
    CHECK_EQ_INT(M_Ints()[0], 8);
    CHECK_EQ_INT(m_Enemy->script.ints[0], 7);
    EclSetup_Teardown();
}

TEST(polar_rounds_each_product_once)
{
    EclSetup_Prepare("polar");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_POLAR_NORMALIZED, 0x3, M_F(10016.0f),
        M_F(10017.0f), M_F(2.5f), M_F(5.0f));
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_POLAR, 0x3, M_F(10018.0f), M_F(10019.0f),
        M_F(2.5f), M_F(5.0f));
    M_Start(ECL_FILE_ENEMY);
    // Rounding cos and sin to float before the multiply gives
    // -0x1.005daep+2 and 0x1.7f05acp+1.
    CHECK(M_Floats()[0] == -0x1.005db0p+2f);
    CHECK(M_Floats()[1] == 0x1.7f05aep+1f);
    CHECK(M_Floats()[2] == -0x1.005db0p+2f);
    CHECK(M_Floats()[3] == 0x1.7f05aep+1f);
    EclSetup_Teardown();
}

TEST(call_arguments_are_enemy_ecls_even_in_the_character_file)
{
    EclSetup_Prepare("call_args");
    EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_ENEMY);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_SET_INT, 0x1, 10061, 5);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_CALL, 0, 1);
    M_INSTR(M_ENEMY, 1, 0, ECL_OP_SET_INT, 0x3, 10000, 10053);
    EclBuilder_BeginSub(M_C);
    EclBuilder_BeginSub(M_C);
    // The character's file reads enemy.ecl's 10061, and calls with its own
    // arguments, which stay 0.
    M_INSTR(M_C, 0, 0, ECL_OP_SET_INT, 0x3, 10002, 10061);
    M_INSTR(M_C, 0, 0, ECL_OP_CALL, 0, 1);
    M_INSTR(M_C, 1, 0, ECL_OP_SET_INT, 0x3, 10000, 10053);
    M_Start(ECL_FILE_ENEMY);
    CHECK_EQ_INT(M_Ints()[0], 5);
    CHECK_EQ_INT(m_Enemy->script.depth, 1);
    ENEMY *const other =
        EclSetup_Spawn(ECL_FILE_CHARACTER, 0, (VEC3) {}, false);
    CHECK_EQ_INT(other->script.state.vars.ints[2], 5);
    CHECK_EQ_INT(other->script.state.vars.ints[0], 0);
    CHECK_EQ_INT(other->script.state.file, ECL_FILE_CHARACTER);
    EclSetup_Teardown();
}

TEST(run_waits_jumps_and_loops_on_the_timer)
{
    EclSetup_Prepare("run");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_WAIT, 0, 3);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_INCREMENT, 0x1, 10000);
    // Every difficulty bit is needed.
    EclBuilder_Instr(
        M_ENEMY, sub, 1, ECL_OP_INCREMENT, 0x7f, 0x1,
        (const uint32_t[]) { 10000 }, 1);
    const int32_t top = M_INSTR(M_ENEMY, sub, 2, ECL_OP_INCREMENT, 0x1, 10001);
    const int32_t loop = M_INSTR(M_ENEMY, sub, 3, ECL_OP_LOOP, 0, 2, 0, 3);
    M_Target(M_ENEMY, sub, loop, 1, top);
    const int32_t jump =
        M_INSTR(M_ENEMY, sub, 3, ECL_OP_JUMP_LESS_INT, 0x1, 10001, 5, 3, 0);
    M_INSTR(M_ENEMY, sub, 3, ECL_OP_SET_INT, 0x1, 10002, 1);
    const int32_t end = M_INSTR(M_ENEMY, sub, 3, ECL_OP_ADD_TIME, 0, 10);
    M_Target(M_ENEMY, sub, jump, 3, end);
    M_INSTR(M_ENEMY, sub, 14, ECL_OP_SET_INT, 0x1, 10003, 1);
    M_Start(ECL_FILE_ENEMY);
    // The wait holds the timer as well.
    M_Frames(3);
    CHECK_EQ_INT(M_Ints()[0], 0);
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[0], 1);
    // The loop's count lives in the instruction: three runs of its body.
    M_Frames(4);
    CHECK_EQ_INT(M_Ints()[1], 3);
    CHECK_EQ_INT(M_Ints()[2], 0);
    CHECK_EQ_INT(M_Ints()[3], 0);
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[3], 1);
    EclSetup_Teardown();
}

TEST(a_conditional_jump_keeps_the_time_after_its_frame)
{
    EclSetup_Prepare("jump_time");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    const int32_t jump = M_INSTR(
        M_ENEMY, sub, 1, ECL_OP_JUMP_GREATER_EQUAL_INT, 0x1, 10000, 0, 20, 0);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_INT, 0x1, 10001, 1);
    const int32_t target =
        M_INSTR(M_ENEMY, sub, 20, ECL_OP_SET_INT, 0x1, 10002, 1);
    M_INSTR(M_ENEMY, sub, 21, ECL_OP_SET_INT, 0x1, 10003, 1);
    M_Target(M_ENEMY, sub, jump, 3, target);
    const int32_t loop = M_INSTR(M_ENEMY, sub, 23, ECL_OP_JUMP, 0, 30, 0);
    const int32_t back =
        M_INSTR(M_ENEMY, sub, 30, ECL_OP_SET_INT, 0x1, 10004, 1);
    M_Target(M_ENEMY, sub, loop, 1, back);
    M_INSTR(M_ENEMY, sub, 31, ECL_OP_SET_INT, 0x1, 10005, 1);
    M_Start(ECL_FILE_ENEMY);
    // The jump runs its target at once, but the next frame goes on at 2,
    // not 21.
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[2], 1);
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy->script.current->timer.current, 3);
    CHECK_EQ_INT(M_Ints()[3], 0);
    M_Frames(19);
    CHECK_EQ_INT(M_Ints()[3], 1);
    // A jump sets the time for good.
    M_Frames(2);
    CHECK_EQ_INT(M_Ints()[4], 1);
    M_Frames(1);
    CHECK_EQ_INT(M_Ints()[5], 1);
    EclSetup_Teardown();
}

TEST(calls_return_and_interrupts_start_enemy_ecl_subroutines)
{
    EclSetup_Prepare("calls");
    EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_ENEMY);
    M_INSTR(M_ENEMY, 1, 0, ECL_OP_INCREMENT, 0x1, 10008);
    M_NOARGS(M_ENEMY, 1, 0, ECL_OP_RETURN);
    EclBuilder_BeginSub(M_C);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_C, 1, 0, ECL_OP_SET_INT, 0x1, 10009, 2);
    M_NOARGS(M_C, 1, 0, ECL_OP_RETURN);
    M_INSTR(M_C, 0, 0, ECL_OP_SET_INTERRUPT, 0, 1, 3);
    M_INSTR(M_C, 0, 0, ECL_OP_INTERRUPT, 0, 3);
    M_INSTR(M_C, 0, 0, ECL_OP_CALL, 0, 1);
    M_INSTR(M_C, 0, 1, ECL_OP_SET_INT, 0x1, 10010, 1);
    M_INSTR(M_C, 0, 1, ECL_OP_SET_INT, 0x1, 10011, 1);
    M_Start(ECL_FILE_CHARACTER);
    // The interrupt ran enemy.ecl's subroutine 1, the call the file's own,
    // and both returned.
    const int32_t *const ints = m_Enemy->script.ints;
    CHECK_EQ_INT(ints[0], 1);
    CHECK_EQ_INT(ints[1], 2);
    CHECK_EQ_INT(m_Enemy->script.depth, 0);
    CHECK_EQ_INT(m_Enemy->script.state.file, ECL_FILE_CHARACTER);
    // A pending interrupt resumes after the instruction due next.
    m_Enemy->script.pending_interrupt = 3;
    M_Frames(1);
    CHECK_EQ_INT(ints[0], 2);
    CHECK_EQ_INT(ints[2], 0);
    CHECK_EQ_INT(ints[3], 1);
    EclSetup_Teardown();
}

TEST(threads_run_enemy_ecl_after_the_main_context)
{
    EclSetup_Prepare("threads");
    EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_ENEMY);
    M_INSTR(M_ENEMY, 1, 0, ECL_OP_INCREMENT, 0x1, 10000);
    M_INSTR(M_ENEMY, 1, 0, ECL_OP_SET_INT, 0x3, 10001, 10008);
    M_INSTR(M_ENEMY, 1, 2, ECL_OP_ADD_TIME, 0, 0);
    M_NOARGS(M_ENEMY, 1, 2, ECL_OP_RETURN);
    EclBuilder_BeginSub(M_C);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_C, 0, 0, ECL_OP_SET_INT, 0x1, 10000, 40);
    M_INSTR(M_C, 0, 0, ECL_OP_START_THREAD, 0, 1, 1);
    M_INSTR(M_C, 0, 0, ECL_OP_SET_INT, 0x1, 10008, 9);
    M_INSTR(M_C, 0, 0, ECL_OP_START_THREAD, 0, 2, -1);
    M_Start(ECL_FILE_CHARACTER);
    const ENEMY_THREAD *const thread = m_Enemy->script.threads[1];
    CHECK(thread != nullptr);
    CHECK(m_Enemy->script.threads[2] == nullptr);
    // It started with the variables of the main context, and ran after
    // the rest of it.
    CHECK_EQ_INT(thread->state.file, ECL_FILE_ENEMY);
    CHECK_EQ_INT(thread->state.vars.ints[0], 41);
    CHECK_EQ_INT(thread->state.vars.ints[1], 9);
    CHECK_EQ_INT(M_Ints()[0], 40);
    // Its return at the bottom of its stack frees it.
    M_Frames(2);
    CHECK(m_Enemy->script.threads[1] == nullptr);
    EclSetup_Teardown();
}

TEST(a_curve_on_the_position_becomes_a_velocity)
{
    EclSetup_Prepare("interp");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    const uint32_t curve[8] = {
        M_F(10042.0f), 4, 0, 0, M_F(0.0f), M_F(8.0f), 0, 0,
    };
    EclBuilder_Instr(M_ENEMY, sub, 0, ECL_OP_INTERPOLATE, 0xff, 0, curve, 8);
    M_Start(ECL_FILE_ENEMY);
    CHECK(m_Enemy->move.velocity.x == 2.0f - 10.0f);
    CHECK(m_Enemy->move.pos.x == 10.0f);
    EclSetup_Teardown();
}

// Returns the angle from pos to side's player.
static float M_AngleToPlayer(const SIDE_ID side, const VEC3 pos)
{
    const VEC3 to = Vec3_Sub(g_Players[side].pos, pos);
    CHECK(to.x != 0.0f || to.y != 0.0f);
    return X87_Atan2(to.y, to.x);
}

TEST(aims_take_the_angle_from_the_enemy_to_the_player)
{
    EclSetup_Prepare("aim");
    EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_SET_FLOAT, 0x3, M_F(10016.0f), M_F(10048.0f));
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_AIM_AT_PLAYER, 0, M_F(0.0f), M_F(2.0f));
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_SET_LASER_INDEX, 0, 2);
    M_INSTR(
        M_ENEMY, 0, 0, ECL_OP_LASER, 0, 0, M_F(1.0f), M_F(0.0f), M_F(0.0f),
        M_F(64.0f), M_F(64.0f), M_F(30.0f), 30, 60, 20, 10, 10, 0);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_AIM_LASER, 0, 2, M_F(0.25f));
    M_INSTR(
        M_ENEMY, 1, 0, ECL_OP_MOVE_AT_PLAYER, 0, 0, 0, M_F(0.0f), M_F(2.0f));
    M_Start(ECL_FILE_ENEMY);
    const float angle = M_AngleToPlayer(m_Enemy->side, m_Enemy->move.pos);
    CHECK(M_Floats()[0] == angle);
    CHECK(m_Enemy->move.angle == angle);
    const LASER *const laser = m_Enemy->shots.lasers[2];
    CHECK(laser != nullptr);
    const float aim = M_AngleToPlayer(m_Enemy->side, laser->pos) + 0.25f;
    CHECK(laser->angle == aim);
    const VEC3 pos = { 40.0f, 60.0f, 0.0f };
    ENEMY *const mover = EclSetup_Spawn(ECL_FILE_ENEMY, 1, pos, false);
    CHECK(mover->move.angle == M_AngleToPlayer(mover->side, pos));
    EclSetup_Teardown();
}

TEST(moves_set_their_motion_from_the_shown_position)
{
    EclSetup_Prepare("move");
    for (int32_t i = 0; i < 3; i++) {
        EclBuilder_BeginSub(M_ENEMY);
    }
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_MOVE_TO, 0, 10, 0, M_F(30.0f), M_F(140.0f));
    M_INSTR(M_ENEMY, 1, 0, ECL_OP_SET_MOTION, 0, M_F(0.0f), M_F(2.0f));
    M_INSTR(M_ENEMY, 1, 1, ECL_OP_SET_ACCELERATION, 0, M_F(0.5f));
    M_INSTR(M_ENEMY, 2, 0, ECL_OP_MOVE_ANGLE, 0, 8, 0, M_F(0.3f), M_F(1.7f));
    M_Start(ECL_FILE_ENEMY);
    // The first frame moves a tenth of the way.
    CHECK(M_Near(m_Enemy->move.velocity.x, 2.0f));
    CHECK(M_Near(m_Enemy->move.velocity.y, 4.0f));
    M_Frames(9);
    CHECK_EQ_INT(m_Enemy->flags.move, ENEMY_MOVE_VELOCITY);
    CHECK(m_Enemy->move.pos.x == 30.0f);
    CHECK(m_Enemy->move.pos.y == 140.0f);

    ENEMY *const motion =
        EclSetup_Spawn(ECL_FILE_ENEMY, 1, (VEC3) { 0.0f, 50.0f, 0.0f }, false);
    CHECK(motion->move.velocity.x == 2.0f);
    EclSetup_Frames(motion, 1);
    CHECK(motion->move.velocity.x == 2.5f);

    // A timed move by angle takes cos * frames, then * speed.
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale2(0.3f, 8.0f, 1.7f, &x, &y);
    const VEC3 pos = { 5.0f, 50.0f, 0.0f };
    ENEMY *const timed = EclSetup_Spawn(ECL_FILE_ENEMY, 2, pos, false);
    CHECK(timed->move.delta.x == x);
    CHECK(timed->move.delta.y == y);
    ENEMY *const mirrored = EclSetup_Spawn(ECL_FILE_ENEMY, 2, pos, true);
    CHECK(mirrored->move.delta.x == -x);
    CHECK(mirrored->move.start.x == -5.0f);
    EclSetup_Teardown();
}

TEST(flags_take_their_bits)
{
    EclSetup_Prepare("flags");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_FLAGS, 0, 0x3f);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_REMOVE_FLAGS, 0, 0x5);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_FLAGS, 0, 0x0);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_ADD_FLAGS, 0, 0x2);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_ATTACK_LEVEL, 0, 3);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_UNCOUNTED, 0, 1);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_LIFE, 0, 300);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_DEATH_SUB, 0, 0);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_DEATH_EFFECTS, 0, 0x00030201);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_LIFE_CALLBACK, 0, 1, 100, 0);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_TIME_CALLBACK, 0, 60, 0);
    M_Start(ECL_FILE_ENEMY);
    CHECK(!m_Enemy->flags.hit_by_shots);
    CHECK(!m_Enemy->flags.shootable);
    CHECK(!m_Enemy->flags.takes_damage);
    CHECK(m_Enemy->flags.hidden);
    CHECK(m_Enemy->flags.stays_off_screen);
    CHECK(m_Enemy->flags.undying);
    M_Frames(1);
    CHECK(m_Enemy->flags.hit_by_shots);
    CHECK(!m_Enemy->flags.shootable);
    CHECK(m_Enemy->flags.takes_damage);
    M_Frames(1);
    CHECK(m_Enemy->flags.hit_by_shots);
    CHECK(!m_Enemy->flags.shootable);
    CHECK(!m_Enemy->flags.hidden);
    CHECK_EQ_INT(m_Enemy->flags.attack_level, 3);
    CHECK(m_Enemy->flags.uncounted);
    CHECK_EQ_INT(m_Enemy->life, 300);
    CHECK_EQ_INT(m_Enemy->max_life, 300);
    CHECK_EQ_INT(m_Enemy->script.death_sub, 0);
    CHECK_EQ_INT(m_Enemy->death.effect, 1);
    CHECK_EQ_INT(m_Enemy->callbacks.life[1], 100);
    CHECK_EQ_INT(m_Enemy->callbacks.time, 60);
    EclSetup_Teardown();
}

TEST(a_boss_takes_its_slot_and_lends_its_variables)
{
    EclSetup_Prepare("boss");
    EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_ENEMY);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_SET_BOSS, 0, 1);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_SET_LIFE, 0, 500);
    M_INSTR(M_ENEMY, 0, 1, ECL_OP_SET_BOSS, 0, -1);
    // Bit 1 of the mask reads word 1 in boss word 2.
    M_INSTR(M_ENEMY, 1, 0, ECL_OP_GET_BOSS_INT, 0x3, 10000, 10051, 1);
    M_INSTR(M_ENEMY, 1, 0, ECL_OP_GET_BOSS_INT, 0x1, 10001, 10051, 1);
    EclBuilder_BeginSub(M_C);
    M_Start(ECL_FILE_ENEMY);
    CHECK(g_EnemyPools[SIDE_P1].bosses[1] == m_Enemy);
    CHECK(m_Enemy->flags.boss);
    CHECK_EQ_INT(m_Enemy->boss_index, 1);
    ENEMY *const other = EclSetup_Spawn(ECL_FILE_ENEMY, 1, (VEC3) {}, false);
    CHECK_EQ_INT(other->script.state.vars.ints[0], 500);
    CHECK_EQ_INT(other->script.state.vars.ints[1], 10051);
    M_Frames(1);
    CHECK(g_EnemyPools[SIDE_P1].bosses[1] == nullptr);
    CHECK(!m_Enemy->flags.boss);
    EclSetup_Teardown();
}

TEST(fire_fills_the_shooter_or_keeps_the_instruction_for_the_interval)
{
    EclSetup_Prepare("fire");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_SHOT_OFFSET, 0, M_F(0.0f), M_F(8.0f));
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_FIRE_FAN, 0, 1 | (2 << 16), 3, 1, M_F(2.0f),
        M_F(1.0f), M_F(0.5f), M_F(0.1f), 0);
    M_NOARGS(M_ENEMY, sub, 1, ECL_OP_HOLD_FIRE);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_INTERVAL, 0, 4);
    M_INSTR(
        M_ENEMY, sub, 1, ECL_OP_FIRE_RING, 0, 1, 2, 1, M_F(2.0f), M_F(1.0f),
        M_F(0.0f), M_F(0.0f), 0);
    M_Start(ECL_FILE_ENEMY);
    const BULLET_SHOOTER *const shooter = &m_Enemy->shots.shooter;
    CHECK(shooter->pos.x == 10.0f);
    CHECK(shooter->pos.y == 108.0f);
    CHECK_EQ_INT(shooter->type, 1);
    CHECK_EQ_INT(shooter->color, 2);
    CHECK_EQ_INT(shooter->columns, 3);
    CHECK_EQ_INT(shooter->aim, BULLET_AIM_FAN);
    CHECK(shooter->angle1 == 0.5f);
    CHECK(shooter->speed2 == 1.0f);
    CHECK_EQ_INT(M_CountBullets(), 3);
    // Held, the ring waits for the interval.
    M_Frames(1);
    CHECK_EQ_INT(M_CountBullets(), 3);
    CHECK_EQ_INT(m_Enemy->shots.fire_instr.opcode, ECL_OP_FIRE_RING);
    M_Frames(3);
    CHECK_EQ_INT(M_CountBullets(), 5);
    EclSetup_Teardown();
}

TEST(laser_opcodes_reach_the_laser_of_a_slot)
{
    EclSetup_Prepare("laser");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_LASER_INDEX, 0, 2);
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_LASER, 0, 0, M_F(1.0f), M_F(0.0f), M_F(0.0f),
        M_F(64.0f), M_F(64.0f), M_F(30.0f), 30, 60, 20, 10, 10, 0);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_TEST_LASER, 0, 2);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_TURN_LASER, 0, 2, M_F(0.5f));
    M_INSTR(M_ENEMY, sub, 10, ECL_OP_END_LASER, 0, 2);
    M_Start(ECL_FILE_ENEMY);
    const LASER *const laser = m_Enemy->shots.lasers[2];
    CHECK(laser != nullptr && laser->active);
    CHECK(laser->angle == 1.5f);
    CHECK(laser->pos.x == 10.0f);
    CHECK_EQ_INT(m_Enemy->script.state.vars.ints2[2], 1);
    // The bullet pool grows the beam while it starts; ending it then keeps
    // the width it grew to.
    for (int32_t i = 0; i < 10; i++) {
        CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
    }
    CHECK_EQ_INT(laser->state, LASER_ENDING);
    CHECK(laser->width > 0.0f && laser->width < 30.0f);
    CHECK(laser->width == laser->base_width);
    EclSetup_Teardown();
}

TEST(turns_take_six_scripts_of_enemy_anm_or_the_character_anm)
{
    EclSetup_Prepare("turns");
    EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_ENEMY);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_SET_TURNS_FROM, 0, 5);
    M_INSTR(M_ENEMY, 0, 0, ECL_OP_SET_MOTION, 0, M_F(0.0f), M_F(2.0f));
    M_INSTR(M_ENEMY, 1, 0, ECL_OP_SET_CHARACTER_TURNS_FROM, 0, 3);
    M_INSTR(M_ENEMY, 1, 0, ECL_OP_SET_MOTION, 0, M_F(MATH_PI), M_F(2.0f));
    EclBuilder_BeginSub(M_C);
    M_Start(ECL_FILE_ENEMY);
    CHECK_EQ_INT(m_Enemy->turns.still, 5);
    CHECK_EQ_INT(m_Enemy->turns.left, 6);
    CHECK_EQ_INT(m_Enemy->turns.extra, 10);
    CHECK_EQ_INT(m_Enemy->flags.facing, ENEMY_FACING_RIGHT);
    CHECK_EQ_INT(m_Enemy->vm.script_index, ENEMY_FIRST_SCRIPT + 7);
    ENEMY *const other = EclSetup_Spawn(ECL_FILE_ENEMY, 1, (VEC3) {}, false);
    CHECK(other->flags.use_character_anm);
    CHECK_EQ_INT(other->flags.facing, ENEMY_FACING_LEFT);
    CHECK_EQ_INT(other->vm.script_index, PLAYER_FIRST_SPRITE(SIDE_P2) + 4);
    EclSetup_Teardown();
}

TEST(spawns_start_the_character_file_with_the_variables)
{
    EclSetup_Prepare("spawn");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x1, 10000, 6);
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_SPAWN, 0, 1, M_F(4.0f), M_F(5.0f), M_F(0.0f),
        30, 0, 200);
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_SPAWN_RELATIVE, 0, 1, M_F(4.0f), M_F(5.0f),
        M_F(0.0f), 30, 0, 200);
    EclBuilder_BeginSub(M_C);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_C, 1, 0, ECL_OP_INCREMENT, 0x1, 10000);
    M_Start(ECL_FILE_ENEMY);
    const ENEMY *const spawned = &g_EnemyPools[SIDE_P1].enemies[1];
    CHECK(spawned->flags.active);
    CHECK_EQ_INT(spawned->script.state.file, ECL_FILE_CHARACTER);
    CHECK_EQ_INT(spawned->script.state.sub, 1);
    CHECK_EQ_INT(spawned->script.state.vars.ints[0], 7);
    CHECK(spawned->move.pos.x == 4.0f);
    CHECK_EQ_INT(spawned->life, 30);
    CHECK_EQ_INT(spawned->score, 200);
    const ENEMY *const relative = &g_EnemyPools[SIDE_P1].enemies[2];
    CHECK(relative->move.pos.x == 14.0f);
    CHECK(relative->move.pos.y == 105.0f);
    EclSetup_Teardown();
}

TEST(end_laser_restarts_the_timer_once_and_skips_an_empty_slot)
{
    EclSetup_Prepare("end_laser");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_LASER_INDEX, 0, 2);
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_LASER, 0, 0, M_F(1.0f), M_F(0.0f), M_F(0.0f),
        M_F(64.0f), M_F(64.0f), M_F(30.0f), 30, 60, 20, 10, 10, 0);
    M_INSTR(M_ENEMY, sub, 10, ECL_OP_END_LASER, 0, 2);
    M_INSTR(M_ENEMY, sub, 10, ECL_OP_END_LASER, 0, 3);
    M_INSTR(M_ENEMY, sub, 14, ECL_OP_END_LASER, 0, 2);
    M_Start(ECL_FILE_ENEMY);
    const LASER *const laser = m_Enemy->shots.lasers[2];
    for (int32_t i = 0; i < 10; i++) {
        CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
    }
    CHECK_EQ_INT(laser->state, LASER_ENDING);
    CHECK(laser->width == laser->base_width);
    CHECK(m_Enemy->shots.lasers[3] == nullptr);
    const int32_t ended = laser->timer.current;
    CHECK(ended <= 1);
    // A laser that ends already keeps its timer.
    for (int32_t i = 0; i < 5; i++) {
        CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
    }
    CHECK(laser->active);
    CHECK_EQ_INT(laser->state, LASER_ENDING);
    CHECK_EQ_INT(laser->timer.current, ended + 5);
    EclSetup_Teardown();
}

TEST(stage_label_hands_the_label_to_the_enemys_side)
{
    EclSetup_Prepare("stage_label");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_STAGE_LABEL, 0, 9);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_INT, 0x1, 10000, 4);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_STAGE_LABEL, 0x1, 10000);
    M_Start(ECL_FILE_ENEMY);
    CHECK_EQ_INT(g_Stages[SIDE_P1].script.label, 9);
    CHECK_EQ_INT(g_Stages[SIDE_P2].script.label, 0);
    M_Frames(1);
    CHECK_EQ_INT(g_Stages[SIDE_P1].script.label, 4);
    CHECK_EQ_INT(g_Stages[SIDE_P2].script.label, 0);
    Stage_JumpToLabel(SIDE_P1, 0);
    EclSetup_Teardown();
}

TEST(attack_level_keeps_two_bits_and_uncounted_one)
{
    EclSetup_Prepare("attack_level");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_ATTACK_LEVEL, 0, 2);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_UNCOUNTED, 0, 3);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_ATTACK_LEVEL, 0, 5);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_UNCOUNTED, 0, 2);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_INT, 0x1, 10000, 7);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_ATTACK_LEVEL, 0x1, 10000);
    M_INSTR(M_ENEMY, sub, 2, ECL_OP_SET_UNCOUNTED, 0x1, 10000);
    M_Start(ECL_FILE_ENEMY);
    CHECK_EQ_INT(m_Enemy->flags.attack_level, 2);
    CHECK(m_Enemy->flags.uncounted);
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy->flags.attack_level, 1);
    CHECK(!m_Enemy->flags.uncounted);
    M_Frames(1);
    CHECK_EQ_INT(m_Enemy->flags.attack_level, 3);
    CHECK(m_Enemy->flags.uncounted);
    EclSetup_Teardown();
}

TEST(self_opcodes_set_hitboxes_timers_and_bits)
{
    EclSetup_Prepare("self");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_HITBOX, 0, M_F(12.0f), M_F(14.0f));
    M_INSTR(
        M_ENEMY, sub, 0, ECL_OP_SET_EXTRA_HITBOX, 0, M_F(20.0f), M_F(22.0f));
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INVULNERABLE, 0, 50);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_HALTED_BY_BOMB, 0, 1);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INTANGIBLE_IN_BOMB, 0, 3);
    // The byte opcodes read only the low byte of word 0.
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_NO_CALL_STACK, 0, 0x101);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_GRAZEABLE, 0, 1);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_ROTATE_SPRITE, 0, 0x100);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_KEEP_SPELL_CARD, 0, 1);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_DEATH, 0, 0x0e);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_DEATH_SUB, 0, 1);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_DEATH_SUB_ON_TIMER, 0, 0);
    // The spawn sets the phase's life after the first frame.
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_PHASE_LIFE, 0, 120);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_HALTED_BY_BOMB, 0, 2);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_GRAZEABLE, 0, 0x100);
    EclBuilder_BeginSub(M_ENEMY);
    M_Start(ECL_FILE_ENEMY);
    CHECK(m_Enemy->hitbox_size.x == 12.0f);
    CHECK(m_Enemy->hitbox_size.y == 14.0f);
    CHECK(m_Enemy->extra_hitbox_size.x == 20.0f);
    CHECK(m_Enemy->extra_hitbox_size.y == 22.0f);
    const int32_t invulnerable = m_Enemy->invulnerable_timer.current;
    CHECK(invulnerable <= 50 && invulnerable >= 48);
    CHECK(m_Enemy->flags.halted_by_bomb);
    CHECK(m_Enemy->flags.intangible_during_bomb);
    CHECK(m_Enemy->flags.no_call_stack);
    CHECK(m_Enemy->flags.grazeable);
    CHECK_EQ_INT(m_Enemy->draw_list, ENEMY_DRAW_HIGH);
    CHECK(!m_Enemy->flags.rotate_sprite);
    CHECK(m_Enemy->flags.keep_spell_card);
    CHECK_EQ_INT((int32_t)m_Enemy->flags.death, 6);
    CHECK_EQ_INT(m_Enemy->script.death_sub, 1);
    CHECK_EQ_INT(m_Enemy->callbacks.time_sub, 1);
    M_Frames(1);
    CHECK(!m_Enemy->flags.halted_by_bomb);
    CHECK(!m_Enemy->flags.grazeable);
    CHECK_EQ_INT(m_Enemy->callbacks.phase_life, 120);
    EclSetup_Teardown();
}

TEST(world_opcodes_set_sprites_items_and_sounds)
{
    EclSetup_Prepare("world");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_SPRITE_ROTATION, 0, M_F(0.25f));
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_MAIN_SPRITE_OFFSET, 0, 3);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_DRAW_LIST, 0, 1);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_TRAIL, 0, 0x3, 8, 4, 2);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_ITEM_COUNTS, 0, 5, 6);
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_ADD_ORBIT, 0, 0, 0, 0, 0, M_F(32.0f));
    M_INSTR(M_ENEMY, sub, 0, ECL_OP_ADD_ORBIT, 0, 0, 0, 0, 0, M_F(48.0f));
    // The spawn sets the item after the first frame.
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_ITEM, 0, 2);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_PLAY_SOUND, 0, SOUND_EFFECT_TIME_STOP);
    M_INSTR(M_ENEMY, sub, 1, ECL_OP_SET_MAIN_SPRITE_OFFSET, 0, 2);
    M_Start(ECL_FILE_ENEMY);
    CHECK(m_Enemy->vm.rotation.z == 0.25f);
    CHECK(m_Enemy->flags.use_main_sprite_offset);
    CHECK_EQ_INT(m_Enemy->draw_list, 1);
    CHECK_EQ_INT(m_Enemy->trail.flags, 0x3);
    CHECK_EQ_INT(m_Enemy->trail.count, 8);
    CHECK_EQ_INT(m_Enemy->trail.contact_count, 4);
    CHECK_EQ_INT(m_Enemy->trail.step, 2);
    CHECK_EQ_INT(m_Enemy->death.point_items, 5);
    CHECK_EQ_INT(m_Enemy->death.power_items, 6);
    CHECK_EQ_INT(m_Enemy->orbits.count, 2);
    CHECK(m_Enemy->orbits.radius == 48.0f);
    Sound_Reset();
    M_Frames(1);
    CHECK(M_Queued(SOUND_EFFECT_TIME_STOP));
    CHECK(!m_Enemy->flags.use_main_sprite_offset);
    CHECK_EQ_INT(m_Enemy->death.item, 2);
    EclSetup_Teardown();
}

TEST(a_bursting_enemy_fires_three_bullets_at_1_plus_a_tenth_of_rank)
{
    EclSetup_Prepare("burst");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(M_C);
    M_INSTR(M_ENEMY, sub, 1000, ECL_OP_WAIT, 0, 1);
    M_Start(ECL_FILE_ENEMY);
    // A spirit that the focus caught: its script holds it as it bursts.
    m_Enemy->flags.spirit = 1;
    m_Enemy->flags.bursting = true;
    SESSION session = *g_Session;
    session.rank.value = 9;
    Session_Restore(&session);
    for (int32_t i = 0; i < 170 && m_Enemy->flags.active; i++) {
        CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
    }
    CHECK(!m_Enemy->flags.active);
    // 9 * 0.1f rounds up to 0.90000004f, and 1.90000004 ties to even.
    const BULLET *const bullets = g_BulletPools[SIDE_P1].bullets;
    for (int32_t i = 0; i < 3; i++) {
        CHECK(bullets[i].state != BULLET_FREE);
        CHECK(bullets[i].speed == 1.90000010f);
    }
    CHECK_EQ_INT(bullets[3].state, BULLET_FREE);
    EclSetup_Teardown();
}
