#include "tests/test.h"
#include "tests/th09/th09_ecl_builder.h"
#include "tests/th09/th09_ecl_setup.h"
#include "th09/enemy.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "stg/chain.h"

#define M_ENEMY (&g_EclSetupEnemy)

TEST(function_1_freezes_both_sides_as_word_1_says)
{
    EclSetup_Prepare("frozen");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(&g_EclSetupCharacter);
    ECL_INSTR(M_ENEMY, sub, 0, ECL_OP_CALL_FUNC, 0, ECL_FUNC_SET_FROZEN, 1);
    ECL_INSTR(M_ENEMY, sub, 1, ECL_OP_CALL_FUNC, 0, ECL_FUNC_SET_FROZEN, 0);
    ECL_INSTR(
        M_ENEMY, sub, 2, ECL_OP_SET_FRAME_FUNC, 0, ECL_FUNC_SET_FROZEN, 1);
    ECL_INSTR(M_ENEMY, sub, 3, ECL_OP_CALL_FUNC, 0, ECL_FUNC_SET_FROZEN, 0);
    ECL_INSTR(M_ENEMY, sub, 4, ECL_OP_SET_FRAME_FUNC, 0, -1, 0);
    ECL_INSTR(M_ENEMY, sub, 4, ECL_OP_CALL_FUNC, 0, ECL_FUNC_SET_FROZEN, 0);
    EclSetup_Register();
    ENEMY *const enemy = EclSetup_Spawn(ECL_FILE_ENEMY, 0, (VEC3) {}, false);
    CHECK(g_Session->match.frozen[SIDE_P1]);
    CHECK(g_Session->match.frozen[SIDE_P2]);
    EclSetup_Frames(enemy, 1);
    CHECK(!g_Session->match.frozen[SIDE_P1]);
    CHECK(!g_Session->match.frozen[SIDE_P2]);
    // The frame function runs after the instructions of each frame.
    EclSetup_Frames(enemy, 2);
    CHECK(g_Session->match.frozen[SIDE_P1]);
    EclSetup_Frames(enemy, 1);
    CHECK(!g_Session->match.frozen[SIDE_P2]);
    EclSetup_Teardown();
}

TEST(a_freeze_holds_only_the_enemies_after_the_freezer_on_its_frame)
{
    EclSetup_Prepare("frozen_order");
    const int32_t mover = EclBuilder_BeginSub(M_ENEMY);
    const int32_t freezer = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(&g_EclSetupCharacter);
    ECL_INSTR(
        M_ENEMY, mover, 0, ECL_OP_SET_MOTION, 0, ECL_F(0.0f), ECL_F(2.0f));
    ECL_INSTR(M_ENEMY, freezer, 1, ECL_OP_CALL_FUNC, 0, ECL_FUNC_SET_FROZEN, 1);
    EclSetup_Register();
    const VEC3 pos = { 10.0f, 50.0f, 0.0f };
    const ENEMY *const before =
        EclSetup_Spawn(ECL_FILE_ENEMY, mover, pos, false);
    EclSetup_Spawn(ECL_FILE_ENEMY, freezer, pos, false);
    const ENEMY *const after =
        EclSetup_Spawn(ECL_FILE_ENEMY, mover, pos, false);
    CHECK(before < after);
    const float start = after->move.pos.x;
    CHECK_EQ_INT((int32_t)Chain_RunCalc(), (int32_t)CHAIN_RUN_CONTINUE);
    CHECK(g_Session->match.frozen[SIDE_P1]);
    CHECK(before->move.pos.x == start + 2.0f);
    CHECK(after->move.pos.x == start);
    Session_SetFrozen(SIDE_P1, false);
    Session_SetFrozen(SIDE_P2, false);
    EclSetup_Teardown();
}

TEST(the_extra_attack_and_scatter_functions_change_nothing_yet)
{
    EclSetup_Prepare("seams");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(&g_EclSetupCharacter);
    for (int32_t func = 0; func < ECL_FUNC_COUNT; func++) {
        if (func != ECL_FUNC_SET_FROZEN) {
            ECL_INSTR(M_ENEMY, sub, 0, ECL_OP_CALL_FUNC, 0, func, 0);
        }
    }
    EclSetup_Register();
    ENEMY *const enemy = EclSetup_Spawn(ECL_FILE_ENEMY, 0, (VEC3) {}, false);
    CHECK(enemy->flags.active);
    CHECK(!g_Session->match.frozen[SIDE_P1]);
    CHECK(!g_EnemyPools[SIDE_P1].enemies[1].flags.active);
    EclSetup_Teardown();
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

TEST(function_1_sounds_the_time_stop_only_as_it_freezes)
{
    EclSetup_Prepare("frozen_sound");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(&g_EclSetupCharacter);
    ECL_INSTR(M_ENEMY, sub, 1, ECL_OP_CALL_FUNC, 0, ECL_FUNC_SET_FROZEN, 0);
    ECL_INSTR(M_ENEMY, sub, 2, ECL_OP_CALL_FUNC, 0, ECL_FUNC_SET_FROZEN, 1);
    EclSetup_Register();
    ENEMY *const enemy = EclSetup_Spawn(ECL_FILE_ENEMY, 0, (VEC3) {}, false);
    Sound_Reset();
    EclSetup_Frames(enemy, 1);
    CHECK(!M_Queued(SOUND_EFFECT_TIME_STOP));
    EclSetup_Frames(enemy, 1);
    CHECK(M_Queued(SOUND_EFFECT_TIME_STOP));
    CHECK(g_Session->match.frozen[SIDE_P1]);
    Session_SetFrozen(SIDE_P1, false);
    Session_SetFrozen(SIDE_P2, false);
    EclSetup_Teardown();
}

TEST(the_function_may_be_a_variable_but_function_1s_word_never_is)
{
    EclSetup_Prepare("func_var");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(&g_EclSetupCharacter);
    ECL_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x1, 10000, ECL_FUNC_SET_FROZEN);
    ECL_INSTR(M_ENEMY, sub, 0, ECL_OP_SET_INT, 0x1, 10001, 0);
    // Word 1 is 10001 itself, not the 0 of that variable.
    ECL_INSTR(M_ENEMY, sub, 0, ECL_OP_CALL_FUNC, 0x3, 10000, 10001);
    EclSetup_Register();
    EclSetup_Spawn(ECL_FILE_ENEMY, 0, (VEC3) {}, false);
    CHECK(g_Session->match.frozen[SIDE_P1]);
    CHECK(g_Session->match.frozen[SIDE_P2]);
    Session_SetFrozen(SIDE_P1, false);
    Session_SetFrozen(SIDE_P2, false);
    EclSetup_Teardown();
}

TEST(each_seam_runs_as_the_frame_function_and_changes_nothing)
{
    EclSetup_Prepare("seam_frames");
    const int32_t sub = EclBuilder_BeginSub(M_ENEMY);
    EclBuilder_BeginSub(&g_EclSetupCharacter);
    int32_t time = 0;
    for (int32_t func = 0; func < ECL_FUNC_COUNT; func++) {
        if (func != ECL_FUNC_SET_FROZEN) {
            ECL_INSTR(M_ENEMY, sub, time, ECL_OP_SET_FRAME_FUNC, 0, func, 0);
            time++;
        }
    }
    EclSetup_Register();
    ENEMY *const enemy = EclSetup_Spawn(ECL_FILE_ENEMY, 0, (VEC3) {}, false);
    EclSetup_Frames(enemy, time);
    CHECK(enemy->flags.active);
    CHECK(!g_Session->match.frozen[SIDE_P1]);
    CHECK(!g_Session->match.frozen[SIDE_P2]);
    CHECK(!g_EnemyPools[SIDE_P1].enemies[1].flags.active);
    EclSetup_Teardown();
}
