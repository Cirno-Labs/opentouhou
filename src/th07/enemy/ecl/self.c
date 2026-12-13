#include "th07/ascii.h"
#include "th07/bullet_pool.h"
#include "th07/effect_pool.h"
#include "th07/enemy/ecl/vars.h"
#include "th07/enemy/pool.h"
#include "th07/engine_config.h"
#include "th07/gui.h"
#include "th07/item_pool.h"
#include "th07/progress.h"
#include "th07/saves.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"

#define M_SPELL_CIRCLE_SCALE 0.125f
#define M_SOUND_SPELL_END 0xf
#define M_BAR_BOSSES 4 // the bosses whose removal hides the boss bar

static const int32_t m_SpellCardBonuses[ECL_SPELL_CARD_COUNT] = {
    2000000, 2000000, 2200000, 2200000, 2400000, 2400000, 2400000, 2400000,
    2400000, 2400000, 2600000, 2600000, 2600000, 2600000, 2600000, 2600000,
    2600000, 2600000, 2600000, 2600000, 2600000, 2600000, 2600000, 2600000,
    2600000, 2600000, 3000000, 3000000, 3000000, 3000000, 3000000, 3000000,
    3000000, 3000000, 3000000, 3000000, 3000000, 3000000, 3000000, 3000000,
    3000000, 3000000, 3000000, 3000000, 3500000, 3500000, 3500000, 3500000,
    3500000, 3500000, 3500000, 3500000, 3500000, 3500000, 3500000, 3500000,
    3500000, 3500000, 3500000, 3500000, 3500000, 3500000, 3500000, 3500000,
    3500000, 3500000, 3500000, 3500000, 4000000, 4000000, 4000000, 4000000,
    4000000, 4000000, 4000000, 4000000, 4000000, 4000000, 4000000, 4000000,
    4000000, 4000000, 4000000, 4000000, 4000000, 4000000, 4000000, 4000000,
    5000000, 5000000, 5000000, 5000000, 5000000, 5000000, 5000000, 5000000,
    5000000, 5000000, 5000000, 5000000, 5000000, 5000000, 5000000, 5000000,
    5000000, 5000000, 5000000, 5000000, 5000000, 5000000, 5000000, 5000000,
    3000000, 3000000, 3000000, 3000000, 6000000, 6000000, 7000000, 7000000,
    7000000, 7000000, 7000000, 7000000, 7000000, 7000000, 4000000, 7000000,
    7000000, 7000000, 8000000, 8000000, 8000000, 8000000, 8000000, 8000000,
    8000000, 8000000, 4000000, 8000000, 4000000,
};

static void M_SetBossMarker(const int32_t index, const int16_t interrupt)
{
    // The original also writes the markers of bosses 4 to 7, past its
    // four.
    if (index < ASCII_BOSS_MARKER_COUNT) {
        Ascii_InterruptBossMarker(index, interrupt);
    }
}

ECL_STEP EnemyEcl_StartSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The name is translated only where it is drawn. The spell card
    // history keeps the ECL's name, because the score file checks its
    // bytes.
    Gui_ShowSpellCardName(
        EnemyEcl_GetArgShort(instr, 0),
        EngineConfig_GetSpellName(EnemyEcl_GetArgShort(instr, 1), instr->text));
    const BULLET_DROPS drops = BulletPool_ClearAllToItems();
    ItemPool_SpawnDrops(drops.drops, drops.count);
    Stage_StartSpellCard();
    const uint16_t index = (uint16_t)EnemyEcl_GetArgShort(instr, 1);
    const int32_t seconds = enemy->callbacks.time / 60 + 10;
    ASSERT(seconds != 0);
    EnemyPool_StartSpellCard(index, m_SpellCardBonuses[index], seconds);
    enemy->shots.rank_speed_low = -0.5f;
    enemy->shots.rank_speed_high = 0.5f;
    enemy->shots.rank_columns_low = 0;
    enemy->shots.rank_columns_high = 0;
    enemy->shots.rank_rows_low = 0;
    enemy->shots.rank_rows_high = 0;
    EFFECT *const circle = EffectPool_SpawnReserved(
        EFFECT_SPELL_CIRCLE, enemy->move.pos, 1, COLOR_WHITE);
    enemy->orbits.effects[ENEMY_SPELL_CIRCLE] = circle;
    ANM_VM *const vm = &circle->vm;
    Timer_Set(&vm->interp_time[ANM_INTERP_SCALE], 0);
    vm->interp_length[ANM_INTERP_SCALE] = enemy->callbacks.time;
    vm->interp_ease[ANM_INTERP_SCALE] = ANM_EASE_LINEAR;
    vm->scale_from = (VEC2) { vm->scale_x, vm->scale_y };
    vm->scale_to = (VEC2) { M_SPELL_CIRCLE_SCALE, M_SPELL_CIRCLE_SCALE };
    circle->pos = enemy->move.pos;
    enemy->flags.spell_circle_detached = false;
    Progress_AddSpellCardAttempt(g_EnemyPool->spell_card.index, instr->text);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_EndSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (g_EnemyPool->spell_card.state != ENEMY_SPELL_NONE) {
        Gui_EndSpellCardName();
        if (g_EnemyPool->spell_card.state == ENEMY_SPELL_RUNNING) {
            int32_t bonus;
            const BULLET_DROPS drops =
                BulletPool_ClearAllWithBonus(ECL_CLEAR_BONUS, true, &bonus);
            ItemPool_SpawnDrops(drops.drops, drops.count);
            bonus = EnemyPool_ClearForBonus(ECL_CLEAR_BONUS, bonus);
            if (bonus != 0) {
                Session_AddScore(bonus);
                Gui_ShowBonusPopup(bonus);
            }
            if (g_EnemyPool->spell_card.capturable) {
                bonus = g_EnemyPool->spell_card.bonus
                    + g_EnemyPool->spell_card.graze_bonus;
                Gui_ShowSpellCardBonus(bonus);
                Session_AddScore(bonus);
                Progress_AddSpellCardCapture(
                    g_EnemyPool->spell_card.index, bonus);
                Session_AddSpellCardCapture();
            }
        }
        EnemyPool_EndSpellCard();
        for (int32_t i = 0; i < ENEMY_BOSS_COUNT; i++) {
            ENEMY *const boss = g_EnemyPool->bosses[i];
            if (boss != nullptr
                && boss->orbits.effects[ENEMY_SPELL_CIRCLE] != nullptr) {
                boss->orbits.effects[ENEMY_SPELL_CIRCLE]->active = false;
                boss->orbits.effects[ENEMY_SPELL_CIRCLE] = nullptr;
            }
        }
        Sound_PlayEffect(M_SOUND_SPELL_END);
    }
    Stage_EndSpellCard();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) >= 0) {
        const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
        ASSERT(index < ENEMY_BOSS_COUNT);
        EnemyPool_AssignBoss(index, enemy);
        Gui_ShowBoss();
        enemy->flags.boss = true;
        enemy->boss_index = (uint8_t)EnemyEcl_GetIntArg(enemy, instr, 0);
        M_SetBossMarker(enemy->boss_index, 1);
    } else {
        if (enemy->boss_index < M_BAR_BOSSES) {
            Gui_HideBoss();
        }
        ASSERT(enemy->boss_index < ENEMY_BOSS_COUNT);
        EnemyPool_AssignBoss(enemy->boss_index, nullptr);
        enemy->flags.boss = false;
        M_SetBossMarker(enemy->boss_index, 2);
        Enemy_FadeOutOrbits(enemy);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->max_life = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->life = enemy->max_life;
    if (enemy->boss_index == 0 && enemy->flags.boss) {
        Gui_ClearBossSections();
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetBossSection(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < GUI_BOSS_SECTION_COUNT);
    // The two fractions evaluate in the order of the decompilation.
    const float end =
        (float)EnemyEcl_GetIntArg(enemy, instr, 1) / (float)enemy->max_life;
    const float start =
        (float)EnemyEcl_GetIntArg(enemy, instr, 2) / (float)enemy->max_life;
    Gui_ShowBossSection(index, end, start, EnemyEcl_GetIntArg(enemy, instr, 3));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetBossLives(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Gui_ShowBossLives(EnemyEcl_GetIntArg(enemy, instr, 0));
    Session_AddProgressFrames(1800);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetKeepSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.keep_spell_card = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ReadUnused(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The original keeps it where nothing reads it.
    EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetSpellCircle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.spell_circle_detached =
        (EnemyEcl_GetIntArg(enemy, instr, 0) & 1) != 0;
    if (!enemy->flags.spell_circle_detached) {
        EFFECT *const circle = enemy->orbits.effects[ENEMY_SPELL_CIRCLE];
        ASSERT(circle != nullptr);
        circle->pos.x = EnemyEcl_GetFloatArg(enemy, instr, 1);
        circle->pos.y = EnemyEcl_GetFloatArg(enemy, instr, 2);
        circle->pos.z = EnemyEcl_GetFloatArg(enemy, instr, 3);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeathEffects(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->death.effect = (int8_t)EnemyEcl_GetArgByte(instr, 0);
    enemy->death.particle_color = EnemyEcl_GetArgByte(instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->hitbox_size.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->hitbox_size.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->hitbox_size.z = EnemyEcl_GetFloatArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetExtraHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->extra_hitbox_size.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->extra_hitbox_size.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->extra_hitbox_size.z = EnemyEcl_GetFloatArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetContactDamage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.contact_damage = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTakesDamage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.takes_damage = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetHitByShots(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hit_by_shots = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeath(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.death = (ENEMY_DEATH)(instr->args[0].i & 7);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShootable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.shootable = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetRotateSprite(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.rotate_sprite = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetNoCallStack(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.no_call_stack = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetHidden(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hidden = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetGrazeable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.grazeable = (instr->args[0].i & 1) != 0;
    enemy->draw_list = ENEMY_DRAW_HIGH;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetStaysOffScreen(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.stays_off_screen = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetHaltedByBomb(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.halted_by_bomb =
        (EnemyEcl_GetIntArg(enemy, instr, 0) & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeathSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.death_sub = EnemyEcl_GetArgByte(instr, 0);
    ASSERT(EnemyEcl_IsSub(enemy->script.death_sub));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetInterrupt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 1);
    ASSERT(index >= 0 && index < ENEMY_INTERRUPT_COUNT);
    enemy->script.interrupts[index] = EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_InterruptBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ENEMY *const boss = EnemyEcl_GetBoss(EnemyEcl_GetIntArg(enemy, instr, 0));
    if (boss != nullptr) {
        EnemyEcl_GetBoss(EnemyEcl_GetIntArg(enemy, instr, 0))
            ->script.pending_interrupt = EnemyEcl_GetIntArg(enemy, instr, 1);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetCallbackTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->callbacks.timer, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLifeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.life[0] = EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLifeCallbackSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.life_sub[0] = EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLifeCallbackAt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_LIFE_CALLBACK_COUNT);
    enemy->callbacks.life[index] = EnemyEcl_GetIntArg(enemy, instr, 1);
    enemy->callbacks.life_sub[EnemyEcl_GetIntArg(enemy, instr, 0)] =
        EnemyEcl_GetIntArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTimeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTimeCallbackSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time_sub = EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DeathSubOnTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time_sub = enemy->script.death_sub;
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetInvulnerable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->invulnerable_timer, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetPeriodicCall(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(
        &enemy->script.periodic.interval, EnemyEcl_GetIntArg(enemy, instr, 0));
    enemy->script.periodic.sub = EnemyEcl_GetIntArg(enemy, instr, 1);
    Timer_Set(&enemy->script.periodic.timer, 0);
    enemy->script.periodic.vars = enemy->script.state.vars;
    return ECL_STEP_NEXT;
}

void EnemyEcl_UpdateSpellCardBonus(ENEMY *const enemy)
{
    if (!enemy->flags.boss || enemy->boss_index != 0
        || g_EnemyPool->spell_card.state == ENEMY_SPELL_NONE
        || !g_EnemyPool->spell_card.capturable) {
        return;
    }
    EnemyPool_TickSpellCardBonus(
        m_SpellCardBonuses[g_EnemyPool->spell_card.index],
        enemy->flags.keep_spell_card);
}
