#include "th09/enemy/ecl/vars.h"
#include "th09/enemy/pool.h"
#include "th09/player.h"
#include "th09/session.h"
#include "th09/spell_card.h"
#include "th09/stage.h"

#include "core/base/assert.h"

#define M_FLAG_NOT_HIT_BY_SHOTS 0x1
#define M_FLAG_NOT_SHOOTABLE 0x2
#define M_FLAG_NO_DAMAGE 0x4
#define M_FLAG_HIDDEN 0x8
#define M_FLAG_STAYS_OFF_SCREEN 0x10
#define M_FLAG_UNDYING 0x20
#define M_DEATH_MASK 7

static bool M_Bit(const int32_t value)
{
    return (value & 1) != 0;
}

ECL_STEP EnemyEcl_SetHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->hitbox_size.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->hitbox_size.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetExtraHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->extra_hitbox_size.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->extra_hitbox_size.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

// Sets six flags from the bits of word 0: 1 not hit by shots, 2 not
// shootable, 4 no damage, 8 hidden, 0x10 stays off screen, 0x20 undying.
ECL_STEP EnemyEcl_SetFlags(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t value = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->flags.hit_by_shots = (value & M_FLAG_NOT_HIT_BY_SHOTS) == 0;
    enemy->flags.shootable = (value & M_FLAG_NOT_SHOOTABLE) == 0;
    enemy->flags.takes_damage = (value & M_FLAG_NO_DAMAGE) == 0;
    enemy->flags.hidden = (value & M_FLAG_HIDDEN) != 0;
    enemy->flags.stays_off_screen = (value & M_FLAG_STAYS_OFF_SCREEN) != 0;
    enemy->flags.undying = (value & M_FLAG_UNDYING) != 0;
    return ECL_STEP_NEXT;
}

// Sets the flags of the bits of word 0 as opcode 79 reads them, and
// leaves the others.
ECL_STEP EnemyEcl_AddFlags(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t value = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (value & M_FLAG_NOT_HIT_BY_SHOTS) {
        enemy->flags.hit_by_shots = false;
    }
    if (value & M_FLAG_NOT_SHOOTABLE) {
        enemy->flags.shootable = false;
    }
    if (value & M_FLAG_NO_DAMAGE) {
        enemy->flags.takes_damage = false;
    }
    if (value & M_FLAG_HIDDEN) {
        enemy->flags.hidden = true;
    }
    if (value & M_FLAG_STAYS_OFF_SCREEN) {
        enemy->flags.stays_off_screen = true;
    }
    if (value & M_FLAG_UNDYING) {
        enemy->flags.undying = true;
    }
    return ECL_STEP_NEXT;
}

// Clears the flags of the bits of word 0 as opcode 79 reads them.
ECL_STEP EnemyEcl_RemoveFlags(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t value = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (value & M_FLAG_NOT_HIT_BY_SHOTS) {
        enemy->flags.hit_by_shots = true;
    }
    if (value & M_FLAG_NOT_SHOOTABLE) {
        enemy->flags.shootable = true;
    }
    if (value & M_FLAG_NO_DAMAGE) {
        enemy->flags.takes_damage = true;
    }
    if (value & M_FLAG_HIDDEN) {
        enemy->flags.hidden = false;
    }
    if (value & M_FLAG_STAYS_OFF_SCREEN) {
        enemy->flags.stays_off_screen = false;
    }
    if (value & M_FLAG_UNDYING) {
        enemy->flags.undying = false;
    }
    return ECL_STEP_NEXT;
}

// Calls subroutine word 1, never a variable, in the running context of
// boss word 0, to resume after the boss's next instruction.
ECL_STEP EnemyEcl_CallBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ENEMY *const boss =
        EnemyEcl_GetBoss(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    ASSERT(boss != nullptr);
    const int32_t next = boss->script.current->pc + 1;
    EnemyEcl_Call(boss, next, (int16_t)instr->args[1].i);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_InterruptBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ENEMY *const boss =
        EnemyEcl_GetBoss(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (boss != nullptr) {
        boss->script.pending_interrupt =
            (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetKeepSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.keep_spell_card = M_Bit(EnemyEcl_GetArgByte(instr, 0));
    return ECL_STEP_NEXT;
}

// Sets interrupt word 1 to subroutine word 0.
ECL_STEP EnemyEcl_SetInterrupt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 1);
    ASSERT(index >= 0 && index < ENEMY_INTERRUPT_COUNT);
    enemy->script.interrupts[index] =
        (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

// Makes the enemy boss word 0; a negative word releases its boss slot and
// fades its orbits out.
ECL_STEP EnemyEcl_SetBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) >= 0) {
        const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
        ASSERT(index < ENEMY_BOSS_COUNT);
        EnemyPool_SetBoss(enemy->side, index, enemy);
        enemy->flags.boss = true;
        enemy->boss_index = (uint8_t)EnemyEcl_GetIntArg(enemy, instr, 0);
        // ascii: the boss's marker gets interrupt 1.
        enemy->shots.min_distance_sq = 0.0f;
        return ECL_STEP_NEXT;
    }
    ASSERT(enemy->boss_index < ENEMY_BOSS_COUNT);
    EnemyPool_SetBoss(enemy->side, enemy->boss_index, nullptr);
    enemy->flags.boss = false;
    // ascii: the boss's marker gets interrupt 2, and moves out of sight.
    Enemy_FadeOutOrbits(enemy);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeath(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const uint8_t death = EnemyEcl_GetArgByte(instr, 0) & M_DEATH_MASK;
    enemy->flags.death = (ENEMY_DEATH)death;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeathSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.death_sub = EnemyEcl_GetArgShort(instr, 0);
    return ECL_STEP_NEXT;
}

// Sets the life, its maximum and the phase's life.
ECL_STEP EnemyEcl_SetLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->max_life = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->life = enemy->max_life;
    enemy->callbacks.phase_life = enemy->max_life;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetPhaseLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.phase_life = EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetCallbackTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->callbacks.timer, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Sets life callback word 0 at life word 1 with subroutine word 2.
ECL_STEP EnemyEcl_SetLifeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_LIFE_CALLBACK_COUNT);
    enemy->callbacks.life[index] = EnemyEcl_GetIntArg(enemy, instr, 1);
    enemy->callbacks.life_sub[index] = EnemyEcl_GetIntArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

// Sets the time callback at time word 0 with subroutine word 1, and
// restarts the callback timer.
ECL_STEP EnemyEcl_SetTimeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->callbacks.time_sub = EnemyEcl_GetIntArg(enemy, instr, 1);
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

// Makes the time callback run the death subroutine, and restarts the
// callback timer.
ECL_STEP EnemyEcl_DeathSubOnTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time_sub = enemy->script.death_sub;
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

// Sets the death effect from byte 0, and two bytes that nothing reads.
ECL_STEP EnemyEcl_SetDeathEffects(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->death.effect = (int8_t)EnemyEcl_GetArgByte(instr, 0);
    enemy->death.effect2 = EnemyEcl_GetArgByte(instr, 1);
    enemy->death.effect3 = EnemyEcl_GetArgByte(instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetRotateSprite(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.rotate_sprite = M_Bit(EnemyEcl_GetArgByte(instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetNoCallStack(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.no_call_stack = M_Bit(EnemyEcl_GetArgByte(instr, 0));
    return ECL_STEP_NEXT;
}

// Sets grazeable from byte 0, and moves the enemy to the high draw list.
ECL_STEP EnemyEcl_SetGrazeable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.grazeable = M_Bit(EnemyEcl_GetArgByte(instr, 0));
    enemy->draw_list = ENEMY_DRAW_HIGH;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetInvulnerable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->invulnerable_timer, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetHaltedByBomb(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.halted_by_bomb = M_Bit(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetIntangibleInBomb(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t value = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->flags.intangible_during_bomb = M_Bit(value);
    return ECL_STEP_NEXT;
}

// Keeps the low two bits, as the original's two-bit field does.
ECL_STEP EnemyEcl_SetAttackLevel(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t level = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->flags.attack_level = (uint8_t)(level & 3);
    return ECL_STEP_NEXT;
}

// Shows the name of the side's boss attack that waits for it; a boss of
// level 3 also starts its spell card on the stage, with the sprites from
// the other side's character's ANM.
ECL_STEP EnemyEcl_StartBossAttack(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const SIDE_ID side = enemy->side;
    if (enemy->flags.attack_level < 3) {
        SpellCard_ShowName(side, false);
    } else if (SpellCard_ShowName(side, true)) {
        const SIDE_ID other = side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
        const int32_t character = g_Session->run.characters[other];
        Stage_StartSpellCard(
            side,
            PLAYER_FIRST_SPRITE(other)
                + g_PlayerCharacters[character]->boss_script);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetUncounted(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.uncounted = M_Bit(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}
