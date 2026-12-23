#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/screen_effect.h"
#include "th10/sound.h"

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
