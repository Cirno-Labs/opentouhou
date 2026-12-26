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

ECL_STEP EnemyEcl_PlaySound(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    Sound_PlayEffectAt(EnemyEcl_GetIntArg(enemy, instr, 0), enemy->final.pos.x);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ShakeScreen(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t from = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t to = EnemyEcl_GetIntArg(enemy, instr, 2);
    ScreenEffect_Shake(duration, from, to);
    return ECL_STEP_NEXT;
}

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

ECL_STEP EnemyEcl_WaitMsg(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const bool held = Gui_IsMsgRunning() && g_Gui->msg.release_frames == 0;
    return held ? ECL_STEP_WAIT : ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_WaitBossClear(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    return g_EnemyPool->bosses[0] != nullptr ? ECL_STEP_WAIT : ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetProgress(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    Gui_SetProgress(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetGameSpeed(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    GameTime_SlowDown(EnemyEcl_GetFloatArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearEnemies(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    EnemyPool_KillAll();
    return ECL_STEP_NEXT;
}
