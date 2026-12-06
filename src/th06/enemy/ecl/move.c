#include "th06/enemy/ecl/vars.h"
#include "th06/enemy/manager.h"
#include "th06/player.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/random.h"

ECL_STEP EnemyEcl_MoveAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t duration = instr->args[0];
    const float angle = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    const float speed = EnemyEcl_GetArgFloat(instr, 2);
    enemy->move.delta.x = X87_Cos(angle) * speed * (float)duration / 2.0f;
    enemy->move.delta.y = X87_Sin(angle) * speed * (float)duration / 2.0f;
    enemy->move.delta.z = 0.0f;
    enemy->move.start = enemy->move.pos;
    enemy->move.duration = duration;
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->flags.move = ENEMY_MOVE_TO;
    enemy->flags.ease = (ENEMY_EASE)(instr->opcode - ECL_OP_MOVE_ANGLE_OUT + 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveTo(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float x = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    const float y = EnemyEcl_GetFloatOperand(enemy, &instr->args[2]);
    const float z = EnemyEcl_GetFloatOperand(enemy, &instr->args[3]);
    enemy->move.delta = Vec3_Sub((VEC3) { x, y, z }, enemy->move.pos);
    enemy->move.start = enemy->move.pos;
    enemy->move.duration = instr->args[0];
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->flags.move = ENEMY_MOVE_TO;
    enemy->move.velocity = (VEC3) {};
    enemy->flags.ease = (ENEMY_EASE)(instr->opcode - ECL_OP_MOVE_TO_LINEAR);
    return ECL_STEP_NEXT;
}

// Moves at the angle and speed of the enemy over a duration. The angle is
// resolved as a float operand, so an angle that truncates to a variable
// number reads that variable.
ECL_STEP EnemyEcl_MoveTime(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t duration = instr->args[0];
    const float angle = EnemyEcl_GetFloatOperand(enemy, &enemy->move.angle);
    const float speed = enemy->move.speed;
    enemy->move.delta.x = X87_Cos(angle) * speed * (float)duration / 2.0f;
    enemy->move.delta.y = X87_Sin(angle) * speed * (float)duration / 2.0f;
    enemy->move.delta.z = 0.0f;
    enemy->move.start = enemy->move.pos;
    enemy->move.duration = duration;
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->flags.move = ENEMY_MOVE_TO;
    enemy->flags.ease = (ENEMY_EASE)(instr->opcode - ECL_OP_MOVE_TIME_OUT + 1);
    return ECL_STEP_NEXT;
}

// Picks a random angle and turns it away from the edges of the bounds
// that the enemy is near.
ECL_STEP EnemyEcl_RandomAngleInBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float low = EnemyEcl_GetArgFloat(instr, 0);
    const float high = EnemyEcl_GetArgFloat(instr, 1);
    float angle = Random_F32InRange(high - low) + low;
    if (enemy->move.bounds_min.x + 96.0f > enemy->move.pos.x) {
        if (angle > MATH_HALF_PI) {
            angle = MATH_PI - angle;
        } else if (angle < -MATH_HALF_PI) {
            angle = -MATH_PI - angle;
        }
    }
    if (enemy->move.bounds_max.x - 96.0f < enemy->move.pos.x) {
        if (angle < MATH_HALF_PI && angle >= 0.0f) {
            angle = MATH_PI - angle;
        } else if (angle > -MATH_HALF_PI && angle <= 0.0f) {
            angle = -MATH_PI - angle;
        }
    }
    if (enemy->move.bounds_min.y + 48.0f > enemy->move.pos.y && angle < 0.0f) {
        angle = -angle;
    }
    if (enemy->move.bounds_max.y - 48.0f < enemy->move.pos.y && angle > 0.0f) {
        angle = -angle;
    }
    enemy->move.angle = angle;
    return ECL_STEP_NEXT;
}

// Resolves each component in place, so a component that names a
// component of the position reads the value just copied into it.
ECL_STEP EnemyEcl_SetPos(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const VEC3 previous = enemy->move.pos;
    enemy->move.pos = EnemyEcl_GetArgVec3(instr, 0);
    enemy->move.pos.x = EnemyEcl_GetFloatOperand(enemy, &enemy->move.pos.x);
    enemy->move.pos.y = EnemyEcl_GetFloatOperand(enemy, &enemy->move.pos.y);
    enemy->move.pos.z = EnemyEcl_GetFloatOperand(enemy, &enemy->move.pos.z);
    Enemy_ClampPos(enemy);
    if (enemy->move.pos.x != previous.x || enemy->move.pos.y != previous.y
        || enemy->move.pos.z != previous.z) {
        Enemy_RenewPresentation(enemy);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.velocity = EnemyEcl_GetArgVec3(instr, 0);
    enemy->move.velocity.x =
        EnemyEcl_GetFloatOperand(enemy, &enemy->move.velocity.x);
    enemy->move.velocity.y =
        EnemyEcl_GetFloatOperand(enemy, &enemy->move.velocity.y);
    enemy->move.velocity.z =
        EnemyEcl_GetFloatOperand(enemy, &enemy->move.velocity.z);
    enemy->flags.move = ENEMY_MOVE_VELOCITY;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetAngleSpeed(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angle = EnemyEcl_GetFloatOperand(enemy, &instr->args[0]);
    enemy->move.speed = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetAngularVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angular_velocity =
        EnemyEcl_GetFloatOperand(enemy, &instr->args[0]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AimAtPlayer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angle =
        Player_GetAngleFrom(enemy->move.pos) + EnemyEcl_GetArgFloat(instr, 0);
    enemy->move.speed = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetSpeed(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.speed = EnemyEcl_GetFloatOperand(enemy, &instr->args[0]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetAcceleration(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.acceleration = EnemyEcl_GetFloatOperand(enemy, &instr->args[0]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.bounds_min = (VEC2) {
        EnemyEcl_GetArgFloat(instr, 0),
        EnemyEcl_GetArgFloat(instr, 1),
    };
    enemy->move.bounds_max = (VEC2) {
        EnemyEcl_GetArgFloat(instr, 2),
        EnemyEcl_GetArgFloat(instr, 3),
    };
    enemy->flags.clamp_pos = true;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.clamp_pos = false;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float low = EnemyEcl_GetArgFloat(instr, 0);
    const float high = EnemyEcl_GetArgFloat(instr, 1);
    enemy->move.angle = Random_F32InRange(high - low) + low;
    return ECL_STEP_NEXT;
}
