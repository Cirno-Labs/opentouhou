#include "th07/enemy.h"

#include "th07/ascii.h"
#include "th07/bullet.h"
#include "th07/ecl/handlers.h"
#include "th07/effect.h"
#include "th07/gui.h"
#include "th07/saves.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "stg/translation.h"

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

ECL_STEP Ecl_StartSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The name is translated only where it is drawn. The spell card
    // history keeps the ECL's name, because the score file checks its
    // bytes.
    Gui_ShowSpellCardName(
        Ecl_GetArgShort(instr, 0),
        Translation_GetSpellName(Ecl_GetArgShort(instr, 1), instr->text));
    Bullet_ClearAllToItems();
    Stage_StartSpellCard();
    const uint16_t index = (uint16_t)Ecl_GetArgShort(instr, 1);
    const int32_t seconds = enemy->callbacks.time / 60 + 10;
    ASSERT(seconds != 0);
    Enemy_StartSpellCard(index, m_SpellCardBonuses[index], seconds);
    enemy->shots.rank_speed_low = -0.5f;
    enemy->shots.rank_speed_high = 0.5f;
    enemy->shots.rank_columns_low = 0;
    enemy->shots.rank_columns_high = 0;
    enemy->shots.rank_rows_low = 0;
    enemy->shots.rank_rows_high = 0;
    EFFECT *const circle = Effect_SpawnReserved(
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
    if (!g_Session->run.in_replay) {
        Saves_AddSpellCardAttempt(g_Enemies->spell_card.index, instr->text);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_EndSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (g_Enemies->spell_card.state != ENEMY_SPELL_NONE) {
        Gui_EndSpellCardName();
        if (g_Enemies->spell_card.state == ENEMY_SPELL_RUNNING) {
            int32_t bonus = Bullet_ClearAllWithBonus(ECL_CLEAR_BONUS, true);
            bonus = Enemy_ClearForBonus(ECL_CLEAR_BONUS, bonus);
            if (bonus != 0) {
                Session_AddScore(bonus);
                Gui_ShowBonusPopup(bonus);
            }
            if (g_Enemies->spell_card.capturable) {
                bonus = g_Enemies->spell_card.bonus
                    + g_Enemies->spell_card.graze_bonus;
                Gui_ShowSpellCardBonus(bonus);
                Session_AddScore(bonus);
                if (!g_Session->run.in_replay) {
                    Saves_AddSpellCardCapture(
                        g_Enemies->spell_card.index, bonus);
                }
                Session_AddSpellCardCapture();
            }
        }
        Enemy_EndSpellCard();
        for (int32_t i = 0; i < ENEMY_BOSS_COUNT; i++) {
            ENEMY *const boss = g_Enemies->bosses[i];
            if (boss != nullptr
                && boss->orbits.effects[ENEMY_SPELL_CIRCLE] != nullptr) {
                boss->orbits.effects[ENEMY_SPELL_CIRCLE]->active = false;
                boss->orbits.effects[ENEMY_SPELL_CIRCLE] = nullptr;
            }
        }
        Sound_Queue(M_SOUND_SPELL_END);
    }
    Stage_EndSpellCard();
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (Ecl_GetIntArg(enemy, instr, 0) >= 0) {
        const int32_t index = Ecl_GetIntArg(enemy, instr, 0);
        ASSERT(index < ENEMY_BOSS_COUNT);
        Enemy_AssignBoss(index, enemy);
        Gui_ShowBoss();
        enemy->flags.boss = true;
        enemy->boss_index = (uint8_t)Ecl_GetIntArg(enemy, instr, 0);
        M_SetBossMarker(enemy->boss_index, 1);
    } else {
        if (enemy->boss_index < M_BAR_BOSSES) {
            Gui_HideBoss();
        }
        ASSERT(enemy->boss_index < ENEMY_BOSS_COUNT);
        Enemy_AssignBoss(enemy->boss_index, nullptr);
        enemy->flags.boss = false;
        M_SetBossMarker(enemy->boss_index, 2);
        Enemy_FadeOutOrbits(enemy);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->max_life = Ecl_GetIntArg(enemy, instr, 0);
    enemy->life = enemy->max_life;
    if (enemy->boss_index == 0 && enemy->flags.boss) {
        Gui_ClearBossSections();
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetBossSection(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = Ecl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < GUI_BOSS_SECTION_COUNT);
    // The two fractions evaluate in the order of the decompilation.
    const float end =
        (float)Ecl_GetIntArg(enemy, instr, 1) / (float)enemy->max_life;
    const float start =
        (float)Ecl_GetIntArg(enemy, instr, 2) / (float)enemy->max_life;
    Gui_ShowBossSection(index, end, start, Ecl_GetIntArg(enemy, instr, 3));
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetBossLives(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Gui_ShowBossLives(Ecl_GetIntArg(enemy, instr, 0));
    Session_AddProgressFrames(1800);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetKeepSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.keep_spell_card = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_ReadUnused(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The original keeps it where nothing reads it.
    Ecl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetSpellCircle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.spell_circle_detached =
        (Ecl_GetIntArg(enemy, instr, 0) & 1) != 0;
    if (!enemy->flags.spell_circle_detached) {
        EFFECT *const circle = enemy->orbits.effects[ENEMY_SPELL_CIRCLE];
        ASSERT(circle != nullptr);
        circle->pos.x = Ecl_GetFloatArg(enemy, instr, 1);
        circle->pos.y = Ecl_GetFloatArg(enemy, instr, 2);
        circle->pos.z = Ecl_GetFloatArg(enemy, instr, 3);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetDeathEffects(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->death.effect = (int8_t)Ecl_GetArgByte(instr, 0);
    enemy->death.particle_color = Ecl_GetArgByte(instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->hitbox_size.x = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->hitbox_size.y = Ecl_GetFloatArg(enemy, instr, 1);
    enemy->hitbox_size.z = Ecl_GetFloatArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetExtraHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->extra_hitbox_size.x = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->extra_hitbox_size.y = Ecl_GetFloatArg(enemy, instr, 1);
    enemy->extra_hitbox_size.z = Ecl_GetFloatArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetContactDamage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.contact_damage = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetTakesDamage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.takes_damage = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetHitByShots(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hit_by_shots = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetDeath(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.death = (ENEMY_DEATH)(instr->args[0].i & 7);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetShootable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.shootable = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetRotateSprite(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.rotate_sprite = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetNoCallStack(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.no_call_stack = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetHidden(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hidden = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetGrazeable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.grazeable = (instr->args[0].i & 1) != 0;
    enemy->draw_list = ENEMY_DRAW_HIGH;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetStaysOffScreen(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.stays_off_screen = (instr->args[0].i & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetHaltedByBomb(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.halted_by_bomb = (Ecl_GetIntArg(enemy, instr, 0) & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetDeathSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.death_sub = Ecl_GetArgByte(instr, 0);
    ASSERT(Ecl_IsSub(enemy->script.death_sub));
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetInterrupt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = Ecl_GetIntArg(enemy, instr, 1);
    ASSERT(index >= 0 && index < ENEMY_INTERRUPT_COUNT);
    enemy->script.interrupts[index] = Ecl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_InterruptBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ENEMY *const boss = Ecl_GetBoss(Ecl_GetIntArg(enemy, instr, 0));
    if (boss != nullptr) {
        Ecl_GetBoss(Ecl_GetIntArg(enemy, instr, 0))->script.pending_interrupt =
            Ecl_GetIntArg(enemy, instr, 1);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetCallbackTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->callbacks.timer, Ecl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetLifeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.life[0] = Ecl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetLifeCallbackSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.life_sub[0] = Ecl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetLifeCallbackAt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = Ecl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_LIFE_CALLBACK_COUNT);
    enemy->callbacks.life[index] = Ecl_GetIntArg(enemy, instr, 1);
    enemy->callbacks.life_sub[Ecl_GetIntArg(enemy, instr, 0)] =
        Ecl_GetIntArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetTimeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time = Ecl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetTimeCallbackSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time_sub = Ecl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_DeathSubOnTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time_sub = enemy->script.death_sub;
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetInvulnerable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->invulnerable_timer, Ecl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetPeriodicCall(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->script.periodic.interval, Ecl_GetIntArg(enemy, instr, 0));
    enemy->script.periodic.sub = Ecl_GetIntArg(enemy, instr, 1);
    Timer_Set(&enemy->script.periodic.timer, 0);
    enemy->script.periodic.vars = enemy->script.state.vars;
    return ECL_STEP_NEXT;
}

void Ecl_UpdateSpellCardBonus(ENEMY *const enemy)
{
    if (!enemy->flags.boss || enemy->boss_index != 0
        || g_Enemies->spell_card.state == ENEMY_SPELL_NONE
        || !g_Enemies->spell_card.capturable) {
        return;
    }
    Enemy_TickSpellCardBonus(
        m_SpellCardBonuses[g_Enemies->spell_card.index],
        enemy->flags.keep_spell_card);
}
