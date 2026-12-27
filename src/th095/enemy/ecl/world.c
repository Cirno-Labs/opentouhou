#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/player.h"
#include "th095/session.h"
#include "th095/sound.h"

static VEC3 M_ShotPos(const ENEMY *const enemy)
{
    return Player_ToScreen(Vec3_Add(enemy->world_pos, enemy->shot_offset));
}

ECL_STEP EnemyEcl_PlaySound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    Sound_PlayEffectAt(EnemyEcl_GetIntArg(enemy, instr, 0), enemy->pos.x);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTimeLimit(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    Session_SetTimeLimit(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetPhotoLimit(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    PlayerCamera_SetPhotoLimit(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_EndDeath(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    Player_Fail();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetScoreMultiplier(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    Session_SetScoreMultiplier(EnemyEcl_GetFloatArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SpawnEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (instr->opcode == ECL_OP_SPAWN_EFFECT) {
        const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 0);
        Anm_SpawnAt(ENEMY_POOL_ANM_SLOT, script, M_ShotPos(enemy));
        return ECL_STEP_NEXT;
    }
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 1);
    enemy->effects[index] =
        Anm_SpawnAt(ENEMY_POOL_ANM_SLOT, script, M_ShotPos(enemy));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_InterruptEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    Anm_Interrupt(
        enemy->effects[index], (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetEffectFrozen(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->flags.effect_frozen = EnemyEcl_GetIntArg(enemy, instr, 0) != 0;
    return ECL_STEP_NEXT;
}
