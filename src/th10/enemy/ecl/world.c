#include "th10/bullet_pool.h"
#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/gui/state.h"
#include "th10/laser_pool.h"
#include "th10/screen_effect.h"
#include "th10/sound.h"

#include "core/base/log.h"
#include "core/base/result.h"

// Plays sound effect operand 0, panned to the enemy's position.
ECL_STEP EnemyEcl_PlaySound(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    Sound_PlayEffectAt(EnemyEcl_GetIntArg(enemy, instr, 0), enemy->final.pos.x);
    return ECL_STEP_NEXT;
}

// Shakes the screen for operand 0 frames, by operand 1 pixels at the start
// to operand 2 at the end.
ECL_STEP EnemyEcl_ShakeScreen(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t from = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t to = EnemyEcl_GetIntArg(enemy, instr, 2);
    ScreenEffect_Shake(duration, from, to);
    return ECL_STEP_NEXT;
}

// Starts dialogue script operand 0, cancelling every bullet and laser and
// killing every enemy as the original's dialogue does as it starts
// (0x00415B00), then frees the bullets in the clear rectangle, cancels
// every laser and kills every enemy again, none into items.
ECL_STEP EnemyEcl_StartMsg(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    Result_Log(Gui_StartMsg(index), LOG_LEVEL_ERROR);
    BulletPool_ClearAll();
    LaserPool_CancelAll();
    EnemyPool_KillAll();
    BulletPool_ClearRect();
    LaserPool_CancelAll();
    EnemyPool_KillAll();
    return ECL_STEP_NEXT;
}

// Waits while a dialogue script runs, until it releases the timeline.
ECL_STEP EnemyEcl_WaitMsg(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const bool held = Gui_IsMsgRunning() && g_Gui->msg.release_frames == 0;
    return held ? ECL_STEP_WAIT : ECL_STEP_NEXT;
}

// Waits while boss 0 is set.
ECL_STEP EnemyEcl_WaitBossClear(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    return g_EnemyPool->bosses[0] != nullptr ? ECL_STEP_WAIT : ECL_STEP_NEXT;
}

// Sets the dialogue progress to operand 0, which picks the boss's name.
ECL_STEP EnemyEcl_SetProgress(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    Gui_SetProgress(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Runs the game at speed operand 0.
ECL_STEP EnemyEcl_SetGameSpeed(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    GameTime_SlowDown(EnemyEcl_GetFloatArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Kills the enemies (EnemyPool_KillAll).
ECL_STEP EnemyEcl_ClearEnemies(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    EnemyPool_KillAll();
    return ECL_STEP_NEXT;
}
