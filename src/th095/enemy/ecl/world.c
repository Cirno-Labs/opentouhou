#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/player.h"
#include "th095/session.h"
#include "th095/sound.h"
#include "th095/spell_card.h"
#include "th095/stage.h"

// bullet.anm's script of a spell card's timer, which counts down the
// time left from its variable 10008.
#define M_SCRIPT_SPELL_TIMER 0xd2
#define M_SPELL_TIMER_VAR 4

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

ECL_STEP EnemyEcl_StartSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const VEC3 origin = Player_ToScreen((VEC3) {});
    SpellCard_Start((const uint8_t *)instr->args, origin);
    Stage_StartSpellBackground(ENEMY_POOL_ANM_SLOT, origin);
    Sound_PlayEffect(SOUND_EFFECT_CARD);
    enemy->attached_effect = Anm_SpawnAt(
        PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_SPELL_TIMER,
        Player_ToScreen(enemy->pos));
    ANM_VM *const timer = Anm_Find(enemy->attached_effect);
    if (timer != nullptr) {
        timer->int_vars[M_SPELL_TIMER_VAR] = g_Session->time_left.current;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_EndSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (g_SpellCard->state != SPELL_CARD_ACTIVE) {
        return ECL_STEP_NEXT;
    }
    SpellCard_End();
    Stage_StopSpellBackground();
    Anm_Remove(&enemy->attached_effect);
    return ECL_STEP_NEXT;
}
