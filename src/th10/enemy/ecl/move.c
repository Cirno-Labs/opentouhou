#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"

#include "core/base/assert.h"
#include "core/math/common.h"
#include "stg/angle.h"

// Operands above this set their component; the others leave it.
#define M_UNSET -999999.0

static bool M_IsSet(const float value)
{
    return (double)value > M_UNSET;
}

static ENEMY_MOTION *M_Motion(ENEMY *const enemy, const bool absolute)
{
    return absolute ? &enemy->abs : &enemy->rel;
}

static float M_Normalize(const float angle)
{
    return Angle_AddNormalize(angle, 0.0f);
}

static VEC3 M_BossPos(void)
{
    const ENEMY *const boss = g_EnemyPool->bosses[0];
    ASSERT(boss != nullptr);
    return boss->final.pos;
}

// Moves the motion to x, y, operands 0 and 1, ends its orbit and moves
// the enemy there at once.
ECL_STEP EnemyEcl_MovePos(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    ENEMY_MOTION *const motion =
        M_Motion(enemy, instr->opcode == ECL_OP_MOVE_POS_ABS);
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    if (M_IsSet(x)) {
        motion->pos.x = x;
    }
    if (M_IsSet(y)) {
        motion->pos.y = y;
    }
    motion->orbit = false;
    enemy->final.pos = Vec3_Add(enemy->rel.pos, enemy->abs.pos);
    return ECL_STEP_NEXT;
}

// Sets the angle and speed of the motion, operands 0 and 1, the angle
// mirrored about the vertical for a mirrored enemy, and ends its orbit.
ECL_STEP EnemyEcl_MoveVel(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    ENEMY_MOTION *const motion =
        M_Motion(enemy, instr->opcode == ECL_OP_MOVE_VEL_ABS);
    float angle = EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float speed = EnemyEcl_GetFloatArg(enemy, instr, 1);
    if (M_IsSet(angle)) {
        if (enemy->flags & ENEMY_FLAG_MIRRORED) {
            angle =
                M_Normalize(MATH_HALF_PI - M_Normalize(angle - MATH_HALF_PI));
        }
        motion->angle = M_Normalize(angle);
    }
    if (M_IsSet(speed)) {
        motion->speed = speed;
    }
    motion->orbit = false;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveAdd(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    ENEMY_MOTION *const motion =
        M_Motion(enemy, instr->opcode == ECL_OP_MOVE_ADD_ABS);
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float z = EnemyEcl_GetFloatArg(enemy, instr, 2);
    motion->pos.x += x;
    motion->pos.y += y;
    motion->pos.z += z;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveToBoss(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    M_Motion(enemy, instr->opcode == ECL_OP_MOVE_TO_BOSS_ABS)->pos =
        M_BossPos();
    return ECL_STEP_NEXT;
}

// Moves the centre of the motion's orbit to operands 0 and 1. Then the
// absolute motion of either opcode moves to boss 0.
ECL_STEP EnemyEcl_MoveOrigin(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    ENEMY_MOTION *const motion =
        M_Motion(enemy, instr->opcode == ECL_OP_MOVE_ORIGIN_ABS);
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    if (M_IsSet(x)) {
        motion->velocity.x = x;
    }
    if (M_IsSet(y)) {
        motion->velocity.y = y;
    }
    enemy->abs.pos = M_BossPos();
    return ECL_STEP_NEXT;
}
