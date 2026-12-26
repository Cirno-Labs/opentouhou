#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/gui.h"
#include "th10/item_pool.h"
#include "th10/session.h"
#include "th10/spell_card.h"

#include "core/base/assert.h"

#include <string.h>

#define M_DIFFICULTY_OPERANDS 4
#define M_RANK_HIGH 0x200

#define M_SPELL_NAME_AT 16
#define M_SPELL_NAME_KEY 0x77
#define M_SPELL_NAME_STEP 7
#define M_SPELL_NAME_STEP_STEP 0x10

static int32_t M_DifficultyOperand(void)
{
    const int32_t difficulty = g_Session->run.difficulty;
    if (difficulty < M_DIFFICULTY_OPERANDS - 1) {
        return 1 + difficulty;
    }
    return M_DIFFICULTY_OPERANDS;
}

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

ECL_STEP EnemyEcl_SetLife(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    enemy->life = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->max_life = enemy->life;
    enemy->life_to_interrupt = enemy->life;
    Gui_ClearBossSections();
    return ECL_STEP_NEXT;
}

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

ECL_STEP EnemyEcl_SetBossLives(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    Gui_ShowBossLives(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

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

ECL_STEP EnemyEcl_ResetTimer(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    FrameTimer_Set(&enemy->timer, 0);
    return ECL_STEP_NEXT;
}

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

ECL_STEP EnemyEcl_SelectByRank3(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    M_Select(enemy, instr, g_Session->rank >= M_RANK_HIGH ? 2 : 0);
    return ECL_STEP_NEXT;
}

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

ECL_STEP EnemyEcl_SetMainDrop(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    enemy->drops.main = M_DropType(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}
