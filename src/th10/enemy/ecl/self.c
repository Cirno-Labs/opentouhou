#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"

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
