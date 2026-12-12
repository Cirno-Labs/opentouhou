#include "th08/ascii.h"
#include "th08/enemy/ecl/vars.h"
#include "th08/enemy/pool.h"
#include "th08/gui.h"
#include "th08/session.h"
#include "th08/spell_card.h"

#include "core/base/assert.h"

#define M_FLAG_NOT_HIT_BY_SHOTS 0x1
#define M_FLAG_NOT_SHOOTABLE 0x2
#define M_FLAG_NO_DAMAGE 0x4
#define M_FLAG_HIDDEN 0x8
#define M_FLAG_STAYS_OFF_SCREEN 0x10
#define M_FLAG_UNDYING 0x20
#define M_DEATH_MASK 7
#define M_NOWHERE -999.0f
#define M_PROGRESS_PER_LIFE 1800
#define M_BAR_BOSSES 4

// Practised cards from Last Word 0x8f to 0x92 and 0xab to 0xbe: their
// last spells hit the boss anywhere.
#define M_PRACTICE_ANYWHERE_FIRST 0x8f
#define M_PRACTICE_ANYWHERE_LAST 0x92
#define M_PRACTICE_ANYWHERE2_FIRST 0xab
#define M_PRACTICE_ANYWHERE2_LAST 0xbe

static bool M_Bit(const int32_t value)
{
    return (value & 1) != 0;
}

// Tells whether the script may change the callbacks and death of the
// card: not during the last spell of a spell card practice.
static bool M_CanSetCallbacks(void)
{
    return !g_Session->run.in_spell_card_practice
        || g_Session->fight.last_spell == SESSION_LAST_SPELL_NONE;
}

static void M_SetBossMarker(const int32_t index, const int16_t interrupt)
{
    // The original also writes the markers of bosses 4 to 7, past its
    // four.
    if (index < ASCII_BOSS_MARKER_COUNT) {
        Ascii_InterruptBossMarker(index, interrupt);
    }
}

static void M_HideBossMarker(const int32_t index)
{
    if (index < ASCII_BOSS_MARKER_COUNT) {
        Ascii_MoveBossMarker(index, (VEC3) { M_NOWHERE, M_NOWHERE, 0.0f });
    }
}

static void M_SetAttachedColor2(ENEMY *const enemy, const bool use)
{
    if (enemy->attached_effect != nullptr) {
        enemy->attached_effect->vm.use_color2 = use;
    }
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
// leaves the others. The attached effect shows color2 while shootable.
ECL_STEP EnemyEcl_AddFlags(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t value = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (value & M_FLAG_NOT_HIT_BY_SHOTS) {
        enemy->flags.hit_by_shots = false;
    }
    if (value & M_FLAG_NOT_SHOOTABLE) {
        enemy->flags.shootable = false;
        M_SetAttachedColor2(enemy, false);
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
        M_SetAttachedColor2(enemy, true);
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

ECL_STEP EnemyEcl_SetEmitsEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.emits_sparks = M_Bit(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Calls subroutine word 1, never a variable, in the running context of
// boss word 0, to resume after the boss's next instruction.
ECL_STEP EnemyEcl_CallBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ENEMY *const boss = EnemyEcl_GetBoss(EnemyEcl_GetIntArg(enemy, instr, 0));
    ASSERT(boss != nullptr);
    const int32_t next = boss->script.current->pc + 1;
    EnemyEcl_Call(boss, next, (int16_t)instr->args[1].i);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_InterruptBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ENEMY *const boss = EnemyEcl_GetBoss(EnemyEcl_GetIntArg(enemy, instr, 0));
    if (boss != nullptr) {
        boss->script.pending_interrupt =
            (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    }
    return ECL_STEP_NEXT;
}

// Starts the spell card numbered by the high word of word 0, with the
// portrait in its low word and the bonus in word 1.
ECL_STEP EnemyEcl_StartSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const uint32_t word = (uint32_t)instr->args[0].i;
    SpellCard_Start(
        (int32_t)(word >> 16), instr->text, (int16_t)(word & 0xffff),
        (uint32_t)instr->args[1].i, enemy, instr->comment, instr->note,
        instr->note2);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_EndSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    SpellCard_End();
    return ECL_STEP_NEXT;
}

// Fixes the spell card's ring by bit 0 of int 0, or moves it to floats 1
// to 3 and lets it follow the boss again when int 0 is 0.
ECL_STEP EnemyEcl_SetSpellCircle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t value = EnemyEcl_GetIntArg(enemy, instr, 0);
    SpellCard_FixEffect(M_Bit(value));
    if (value == 0) {
        const VEC3 pos = {
            EnemyEcl_GetFloatArg(enemy, instr, 1),
            EnemyEcl_GetFloatArg(enemy, instr, 2),
            EnemyEcl_GetFloatArg(enemy, instr, 3),
        };
        SpellCard_SetEffectPos(pos);
    }
    return ECL_STEP_NEXT;
}

// Holds the spell card's bonus by bit 0 of int 0.
ECL_STEP EnemyEcl_FreezeSpellBonus(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    SpellCard_FreezeBonus(M_Bit(EnemyEcl_GetIntArg(enemy, instr, 0)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetKeepSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.keep_spell_card = M_Bit(EnemyEcl_GetArgByte(instr, 0));
    SpellCard_KeepBonus();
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

// Makes the enemy boss word 0, with the boss bar for boss 0; a negative
// word releases its boss slot, the bar and its marker, and fades its
// orbits out.
ECL_STEP EnemyEcl_SetBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) >= 0) {
        const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
        ASSERT(index < ENEMY_BOSS_COUNT);
        EnemyPool_AssignBoss(index, enemy);
        if (EnemyEcl_GetIntArg(enemy, instr, 0) == 0) {
            Gui_ShowBoss();
        }
        enemy->flags.boss = true;
        enemy->boss_index = (uint8_t)EnemyEcl_GetIntArg(enemy, instr, 0);
        M_SetBossMarker(enemy->boss_index, 1);
        enemy->shots.min_distance_sq = 0.0f;
        return ECL_STEP_NEXT;
    }
    if (enemy->boss_index < M_BAR_BOSSES) {
        Gui_HideBoss();
    }
    ASSERT(enemy->boss_index < ENEMY_BOSS_COUNT);
    EnemyPool_AssignBoss(enemy->boss_index, nullptr);
    enemy->flags.boss = false;
    M_SetBossMarker(enemy->boss_index, 2);
    Enemy_FadeOutOrbits(enemy);
    M_HideBossMarker(enemy->boss_index);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeath(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (M_CanSetCallbacks()) {
        const uint8_t death = EnemyEcl_GetArgByte(instr, 0) & M_DEATH_MASK;
        enemy->flags.death = (ENEMY_DEATH)death;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDeathSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (M_CanSetCallbacks()) {
        enemy->script.death_sub = EnemyEcl_GetArgShort(instr, 0);
    }
    return ECL_STEP_NEXT;
}

// Sets the life, its maximum and the phase's life; boss 0 clears the
// sections of its bar.
ECL_STEP EnemyEcl_SetLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->max_life = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->life = enemy->max_life;
    enemy->callbacks.phase_life = enemy->max_life;
    if (enemy->boss_index == 0 && enemy->flags.boss) {
        Gui_ClearBossSections();
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetPhaseLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.phase_life = EnemyEcl_GetIntArg(enemy, instr, 0);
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
    Session_AddProgressFrames(M_PROGRESS_PER_LIFE);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetCallbackTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->callbacks.timer, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Sets life callback word 0 at life word 1 with subroutine word 2. In the
// last spell of a practice only the life changes.
ECL_STEP EnemyEcl_SetLifeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const bool subs = M_CanSetCallbacks();
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_LIFE_CALLBACK_COUNT);
    enemy->callbacks.life[index] = EnemyEcl_GetIntArg(enemy, instr, 1);
    if (subs) {
        enemy->callbacks.life_sub[index] = EnemyEcl_GetIntArg(enemy, instr, 2);
    }
    return ECL_STEP_NEXT;
}

// Sets the time callback at time word 0 with subroutine word 1, and
// restarts the callback timer. In the last spell of a practice only the
// time changes.
ECL_STEP EnemyEcl_SetTimeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (M_CanSetCallbacks()) {
        enemy->callbacks.time_sub = EnemyEcl_GetIntArg(enemy, instr, 1);
    }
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

// Sets the death effect from byte 0 and the particle color from byte 1;
// nothing reads byte 2.
ECL_STEP EnemyEcl_SetDeathEffects(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->death.effect = (int8_t)EnemyEcl_GetArgByte(instr, 0);
    enemy->death.particle_color = EnemyEcl_GetArgByte(instr, 1);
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

// Starts a last spell: the boss is halted by bombs, and is hit anywhere
// on stages 6A and 6B, or in the practice of some cards.
ECL_STEP EnemyEcl_StartLastSpell(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Session_SetLastSpell(SESSION_LAST_SPELL_RUNNING);
    bool anywhere = false;
    if (!g_Session->run.in_spell_card_practice) {
        const int32_t stage = g_Session->run.stage;
        anywhere = stage == STAGE_6A || stage == STAGE_6B;
    } else {
        const int16_t card = g_Session->run.practice_spell_card;
        anywhere = (card >= M_PRACTICE_ANYWHERE_FIRST
                    && card <= M_PRACTICE_ANYWHERE_LAST)
            || (card >= M_PRACTICE_ANYWHERE2_FIRST
                && card <= M_PRACTICE_ANYWHERE2_LAST);
    }
    Session_SetBossHitAnywhere(anywhere);
    enemy->flags.halted_by_bomb = true;
    return ECL_STEP_NEXT;
}
