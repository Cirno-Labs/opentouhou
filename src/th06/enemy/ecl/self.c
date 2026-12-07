#include "th06/bullet_pool.h"
#include "th06/enemy/ecl/vars.h"
#include "th06/enemy/pool.h"
#include "th06/gui.h"
#include "th06/item_pool.h"
#include "th06/progress.h"
#include "th06/saves.h"
#include "th06/session.h"
#include "th06/stage.h"

#include "core/base/assert.h"
#include "stg/translation.h"

static const int32_t m_SpellCardBonuses[ECL_SPELL_CARD_COUNT] = {
    200000, 200000, 200000, 200000, 200000, 200000, 200000, 250000,
    250000, 250000, 250000, 250000, 250000, 250000, 300000, 300000,
    300000, 300000, 300000, 300000, 300000, 300000, 300000, 300000,
    300000, 300000, 300000, 300000, 300000, 300000, 300000, 300000,
    400000, 400000, 400000, 400000, 400000, 400000, 400000, 400000,
    500000, 500000, 500000, 500000, 500000, 500000, 600000, 600000,
    600000, 600000, 600000, 700000, 700000, 700000, 700000, 700000,
    700000, 700000, 700000, 700000, 700000, 700000, 700000, 700000,
};

ECL_STEP EnemyEcl_StartSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The name is translated only where it is drawn. The spell card
    // history keeps the ECL's name, because the score file checks its
    // bytes.
    Gui_ShowSpellCardName(
        EnemyEcl_GetArgShort(instr, 0),
        Translation_GetSpellName(EnemyEcl_GetArgShort(instr, 1), instr->text));
    const int32_t index = EnemyEcl_GetArgShort(instr, 1);
    ASSERT(index >= 0 && index < ECL_SPELL_CARD_COUNT);
    EnemyPool_StartSpellCard(index, m_SpellCardBonuses[index]);
    const BULLET_DROPS drops = BulletPool_ClearAllToItems();
    ItemPool_SpawnDrops(drops.drops, drops.count);
    Stage_StartSpellCard();
    enemy->shots.rank_speed_low = -0.5f;
    enemy->shots.rank_speed_high = 0.5f;
    enemy->shots.rank_columns_low = 0;
    enemy->shots.rank_columns_high = 0;
    enemy->shots.rank_rows_low = 0;
    enemy->shots.rank_rows_high = 0;
    Progress_AddSpellCardAttempt(
        g_EnemyPool->spell_card.index, instr->text,
        g_EnemyPool->spell_card.bonus);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_EndSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (g_EnemyPool->spell_card.state != ENEMY_SPELL_NONE) {
        Gui_EndSpellCardName();
        if (g_EnemyPool->spell_card.state == ENEMY_SPELL_RUNNING) {
            const BULLET_DROPS drops =
                BulletPool_ClearAllWithBonus(0x3200, true);
            ItemPool_SpawnDrops(drops.drops, drops.count);
            if (g_EnemyPool->spell_card.capturable) {
                const int32_t bonus = g_EnemyPool->spell_card.bonus
                    + g_EnemyPool->spell_card.bonus * g_Gui->boss.seconds / 10;
                Gui_ShowSpellCardBonus(bonus);
                Session_AddScore(bonus);
                Progress_AddSpellCardCapture(
                    g_EnemyPool->spell_card.index,
                    g_Session->run.character * 2 + g_Session->run.shot_type);
                Session_AddSpellCardCapture();
            }
        }
        EnemyPool_EndSpellCard();
    }
    Stage_EndSpellCard();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = instr->args[0];
    if (index >= 0) {
        ASSERT(index < ENEMY_BOSS_COUNT);
        EnemyPool_AssignBoss(index, enemy);
        Gui_ShowBoss();
        enemy->flags.boss = true;
        enemy->boss_index = (uint8_t)index;
    } else {
        Gui_HideBoss();
        ASSERT(enemy->boss_index < ENEMY_BOSS_COUNT);
        EnemyPool_AssignBoss(enemy->boss_index, nullptr);
        enemy->flags.boss = false;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeathEffects(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->death.effect = EnemyEcl_GetArgByte(instr, 0);
    enemy->death.particle_color = EnemyEcl_GetArgByte(instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->hitbox_size = EnemyEcl_GetArgVec3(instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetContactDamage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.contact_damage = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTakesDamage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.takes_damage = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeath(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.death = (ENEMY_DEATH)(instr->args[0] & 7);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeathSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.death_sub = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetInterrupt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(instr->args[1] >= 0 && instr->args[1] < ENEMY_INTERRUPT_COUNT);
    enemy->script.interrupts[instr->args[1]] = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->max_life = instr->args[0];
    enemy->life = enemy->max_life;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetCallbackTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->callbacks.timer, instr->args[0]);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLifeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.life = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLifeCallbackSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.life_sub = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTimeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time = instr->args[0];
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTimeCallbackSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time_sub = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShootable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.shootable = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetRotateSprite(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.rotate_sprite = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetBossLives(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Gui_ShowBossLives(instr->args[0]);
    Session_AddProgressFrames(1800);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetNoCallStack(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.no_call_stack = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetHidden(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hidden = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DeathSubOnTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time_sub = enemy->script.death_sub;
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetKeepSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.keep_spell_card = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}
