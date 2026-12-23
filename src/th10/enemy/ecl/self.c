#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/item_pool.h"
#include "th10/session.h"

#include "core/base/assert.h"

#include <string.h>

// The difficulties that pick an operand of the SELECT_BY_DIFFICULTY
// opcodes; Extra takes Lunatic's.
#define M_DIFFICULTY_OPERANDS 4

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

// Sets the life and the full life.
ECL_STEP EnemyEcl_SetLife(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    enemy->life = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->max_life = enemy->life;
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

ECL_STEP EnemyEcl_SetInvulnerableTimer(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    FrameTimer_Set(
        &enemy->invulnerable_timer, EnemyEcl_GetIntArg(enemy, instr, 0));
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
