#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/gui.h"
#include "th10/item_pool.h"
#include "th10/session.h"
#include "th10/spell_card.h"

#include "core/base/assert.h"

#include <string.h>

// The difficulties that pick an operand of the SELECT_BY_DIFFICULTY
// opcodes; Extra takes Lunatic's.
#define M_DIFFICULTY_OPERANDS 4
// Is the rank from which SELECT_BY_RANK_3 picks its last operand.
#define M_RANK_HIGH 0x200

// Place the name of the SPELL_START opcodes, in bytes from the first
// operand, and give the key it is XORed with.
#define M_SPELL_NAME_AT 16
#define M_SPELL_NAME_KEY 0x77
#define M_SPELL_NAME_STEP 7
#define M_SPELL_NAME_STEP_STEP 0x10

// Returns the operand that the difficulty picks, from operand 1.
static int32_t M_DifficultyOperand(void)
{
    const int32_t difficulty = g_Session->run.difficulty;
    if (difficulty < M_DIFFICULTY_OPERANDS - 1) {
        return 1 + difficulty;
    }
    return M_DIFFICULTY_OPERANDS;
}

// Sets the size of the box against the player's shots, or with opcode
// SET_CONTACT_BOX the one against the player, to operands 0 and 1.
ECL_STEP EnemyEcl_SetHitbox(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    VEC2 *const size = instr->opcode == ECL_OP_SET_HITBOX
        ? &enemy->hit_size
        : &enemy->contact_size;
    size->x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    size->y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

// Keeps the enemy within the box of centre operands 0 and 1 and size 2
// and 3, or with opcode CLEAR_BOUNDS lets it go.
ECL_STEP EnemyEcl_SetBounds(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    if (instr->opcode == ECL_OP_CLEAR_BOUNDS) {
        enemy->flags &= ~(uint32_t)ENEMY_FLAG_LIMITED;
        return ECL_STEP_NEXT;
    }
    enemy->flags |= ENEMY_FLAG_LIMITED;
    enemy->limit_center.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->limit_center.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->limit_size.x = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->limit_size.y = EnemyEcl_GetFloatArg(enemy, instr, 3);
    return ECL_STEP_NEXT;
}

// Sets the life, the full life and the life left above the next interrupt
// to operand 0, and clears the marks of the boss's life gauge.
ECL_STEP EnemyEcl_SetLife(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    enemy->life = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->max_life = enemy->life;
    enemy->life_to_interrupt = enemy->life;
    Gui_ClearBossSections();
    return ECL_STEP_NEXT;
}

// Marks the boss's life gauge, mark operand 0, at life operand 1 of the
// full life, in color operand 2.
ECL_STEP EnemyEcl_SetBossSection(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < GUI_BOSS_SECTION_COUNT);
    const float life = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const int32_t color = EnemyEcl_GetIntArg(enemy, instr, 2);
    Gui_ShowBossSection(index, life / (float)enemy->max_life, color);
    return ECL_STEP_NEXT;
}

// Starts spell card operand 0, for the difficulty with the
// SPELL_START_DIFFICULTY opcodes, with a time limit of operand 1. The name
// follows the four operands, operand 3 bytes of it, each XORed with a key
// that starts at 0x77 and climbs by a step that starts at 7 and climbs by
// 16.
ECL_STEP EnemyEcl_StartSpell(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    char name[SPELL_CARD_NAME_SIZE] = {};
    const int32_t length = instr->args[3].i;
    ASSERT(length >= 0 && length < SPELL_CARD_NAME_SIZE);
    ASSERT(instr->word_count * 4 >= M_SPELL_NAME_AT + length);
    const uint8_t *const text = (const uint8_t *)instr->args + M_SPELL_NAME_AT;
    uint8_t key = M_SPELL_NAME_KEY;
    uint8_t step = M_SPELL_NAME_STEP;
    for (int32_t i = 0; i < length; i++) {
        name[i] = (char)(text[i] ^ key);
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + M_SPELL_NAME_STEP_STEP);
    }
    const int32_t base = EnemyEcl_GetIntArg(enemy, instr, 0);
    int32_t card = base;
    const int32_t difficulty = g_Session->run.difficulty;
    if (instr->opcode == ECL_OP_SPELL_START_DIFFICULTY) {
        card += difficulty;
    } else if (instr->opcode == ECL_OP_SPELL_START_DIFFICULTY_1) {
        card += difficulty - 1;
    } else if (instr->opcode == ECL_OP_SPELL_START_DIFFICULTY_2) {
        card += difficulty - 2;
    }
    const int32_t frames = EnemyEcl_GetIntArg(enemy, instr, 1);
    SpellCard_Start(card, base, name, frames);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_EndSpell(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    SpellCard_End();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_FreezeSpellBonus(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    SpellCard_FreezeBonus(true);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StopSpellRing(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    SpellCard_StopRing();
    return ECL_STEP_NEXT;
}

// Shows operand 0 as the boss's lives.
ECL_STEP EnemyEcl_SetBossLives(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    Gui_ShowBossLives(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Makes the enemy boss operand 0, or for a negative operand gives up the
// boss slot it holds.
ECL_STEP EnemyEcl_SetBoss(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (index < 0) {
        if (enemy->flags & ENEMY_FLAG_BOSS) {
            EnemyPool_AssignBoss(enemy->boss_index, nullptr);
        }
        enemy->flags &= ~(uint32_t)ENEMY_FLAG_BOSS;
        return ECL_STEP_NEXT;
    }
    enemy->flags |= ENEMY_FLAG_BOSS;
    EnemyPool_AssignBoss(index, enemy);
    enemy->boss_index = index;
    return ECL_STEP_NEXT;
}

// Restarts the timer that the interrupts count on.
ECL_STEP EnemyEcl_ResetTimer(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    FrameTimer_Set(&enemy->timer, 0);
    return ECL_STEP_NEXT;
}

// Binds interrupt operand 0 at life operand 1 and time operand 2 to the
// subroutine the instruction names, for both; a negative life unbinds it
// and keeps the rest.
ECL_STEP EnemyEcl_SetInterrupt(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_INTERRUPT_COUNT);
    ENEMY_INTERRUPT *const interrupt = &enemy->interrupts[index];
    interrupt->life = EnemyEcl_GetIntArg(enemy, instr, 1);
    if (interrupt->life >= 0) {
        interrupt->time = EnemyEcl_GetIntArg(enemy, instr, 2);
        interrupt->life_sub = instr->target;
        interrupt->time_sub = instr->target;
    }
    return ECL_STEP_NEXT;
}

// Makes interrupt operand 0 run the subroutine the instruction names when
// it comes due on the timer.
ECL_STEP EnemyEcl_SetTimeCallback(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_INTERRUPT_COUNT);
    enemy->interrupts[index].time_sub = instr->target;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetInvulnerableTimer(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    FrameTimer_Set(
        &enemy->invulnerable_timer, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Sets ENEMY_FLAG_COVERABLE from bit 0 of operand 0, the covered script
// from operand 1 and the script to swap back to from the main one, and
// clears ENEMY_FLAG_COVERED.
ECL_STEP EnemyEcl_SetCoveredScript(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const uint32_t flags = ENEMY_FLAG_COVERABLE | ENEMY_FLAG_COVERED;
    enemy->flags &= ~flags;
    if (EnemyEcl_GetIntArg(enemy, instr, 0) & 1) {
        enemy->flags |= ENEMY_FLAG_COVERABLE;
    }
    enemy->covered_script = EnemyEcl_GetIntArg(enemy, instr, 1);
    enemy->uncovered_script = enemy->facing_script;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetContactTimer(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    FrameTimer_Set(&enemy->contact_timer, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Sets ENEMY_FLAG_UNTARGETED to bit 0 of operand 0.
ECL_STEP EnemyEcl_SetUntargeted(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) & 1) {
        enemy->flags |= ENEMY_FLAG_UNTARGETED;
    } else {
        enemy->flags &= ~(uint32_t)ENEMY_FLAG_UNTARGETED;
    }
    return ECL_STEP_NEXT;
}

// Sets the flags of operand 0, or with opcode CLEAR_FLAGS clears them.
// The sprites hide while the enemy is intangible and show again after.
ECL_STEP EnemyEcl_SetFlags(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const uint32_t flags = (uint32_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    if (instr->opcode == ECL_OP_SET_FLAGS) {
        enemy->flags |= flags;
        if (enemy->flags & ENEMY_FLAG_INTANGIBLE) {
            Enemy_ShowSprites(enemy, false);
        }
    } else {
        enemy->flags &= ~flags;
        if (!(enemy->flags & ENEMY_FLAG_INTANGIBLE)) {
            Enemy_ShowSprites(enemy, true);
        }
    }
    return ECL_STEP_NEXT;
}

// Sets the variable of operand 0 to operand 1 on Easy, 2 on Normal, 3 on
// Hard and 4 on Lunatic and Extra.
ECL_STEP EnemyEcl_SelectByDifficulty(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t operand = M_DifficultyOperand();
    if (instr->opcode == ECL_OP_SELECT_BY_DIFFICULTY_INT) {
        const int32_t value = EnemyEcl_GetIntArg(enemy, instr, operand);
        *EnemyEcl_GetIntVar(enemy, instr, 0) = value;
    } else {
        const float value = EnemyEcl_GetFloatArg(enemy, instr, operand);
        *EnemyEcl_GetFloatVar(enemy, instr, 0) = value;
    }
    return ECL_STEP_NEXT;
}

// Sets the variable of operand 0 to operand operand, both of the opcode's
// type.
static void M_Select(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t operand)
{
    const bool is_int = instr->opcode == ECL_OP_SELECT_BY_RANK_INT_3
        || instr->opcode == ECL_OP_SELECT_BY_RANK_INT_5;
    if (is_int) {
        const int32_t value = EnemyEcl_GetIntArg(enemy, instr, operand);
        *EnemyEcl_GetIntVar(enemy, instr, 0) = value;
    } else {
        const float value = EnemyEcl_GetFloatArg(enemy, instr, operand);
        *EnemyEcl_GetFloatVar(enemy, instr, 0) = value;
    }
}

// Sets the variable of operand 0 to operand 2 from rank 512 up. Below it
// reads operand 0, the variable itself, as the original does, so the
// variable keeps its value.
ECL_STEP EnemyEcl_SelectByRank3(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    M_Select(enemy, instr, g_Session->rank >= M_RANK_HIGH ? 2 : 0);
    return ECL_STEP_NEXT;
}

// Sets the variable of operand 0 to operand 4 from rank 600 up, 3 from
// 200, 2 from -200 and 1 from -400. Below that it reads operand 0, the
// variable itself, as the original does.
ECL_STEP EnemyEcl_SelectByRank5(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t rank = g_Session->rank;
    int32_t operand = 0;
    if (rank >= 600) {
        operand = 4;
    } else if (rank >= 200) {
        operand = 3;
    } else if (rank >= -200) {
        operand = 2;
    } else if (rank >= -400) {
        operand = 1;
    }
    M_Select(enemy, instr, operand);
    return ECL_STEP_NEXT;
}

// Sets the variable of operand 0 to between operand 1, at rank -1024, and
// operand 2, at rank 1024, by rank.
ECL_STEP EnemyEcl_LerpByRank(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    if (instr->opcode == ECL_OP_LERP_BY_RANK_INT) {
        const int32_t low = EnemyEcl_GetIntArg(enemy, instr, 1);
        const int32_t high = EnemyEcl_GetIntArg(enemy, instr, 2);
        *EnemyEcl_GetIntVar(enemy, instr, 0) = EnemyEcl_LerpRank(low, high);
    } else {
        const float low = EnemyEcl_GetFloatArg(enemy, instr, 1);
        const float high = EnemyEcl_GetFloatArg(enemy, instr, 2);
        *EnemyEcl_GetFloatVar(enemy, instr, 0) =
            EnemyEcl_LerpRankFloat(low, high);
    }
    return ECL_STEP_NEXT;
}

// Returns the drop that item type stands for: a boss drops the boss power
// items for the power items.
static int32_t M_DropType(const ENEMY *const enemy, const int32_t type)
{
    if (!(enemy->flags & ENEMY_FLAG_BOSS)) {
        return type;
    }
    if (type == ITEM_POWER) {
        return ITEM_BOSS_POWER;
    }
    return type == ITEM_BIG_POWER ? ITEM_BOSS_BIG_POWER : type;
}

ECL_STEP EnemyEcl_ClearExtraDrops(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    memset(enemy->drops.counts, 0, sizeof(enemy->drops.counts));
    return ECL_STEP_NEXT;
}

// Sets the count of the drops of item type operand 0 to operand 1.
ECL_STEP EnemyEcl_AddExtraDrop(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t type = M_DropType(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    ASSERT(type > 0 && type < ENEMY_DROP_COUNT);
    enemy->drops.counts[type] = EnemyEcl_GetIntArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDropSpread(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    enemy->drops.spread.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->drops.spread.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DropItems(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    Enemy_DropItems(enemy);
    return ECL_STEP_NEXT;
}

// Sets the main drop to item type operand 0.
ECL_STEP EnemyEcl_SetMainDrop(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    enemy->drops.main = M_DropType(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}
