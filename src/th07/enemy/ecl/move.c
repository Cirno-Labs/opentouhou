#include "th07/enemy/ecl/vars.h"
#include "th07/enemy/manager.h"
#include "th07/player.h"

#include "core/math/x87.h"
#include "stg/angle.h"

static void M_StartAngleMove(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const float angle =
        Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 2), 0.0f);
    // Each product rounds once: the trig result stays at extended
    // precision into the first multiply.
    float x;
    float y;
    float speed = EnemyEcl_GetFloatArg(enemy, instr, 3);
    float frames = (float)EnemyEcl_GetIntArg(enemy, instr, 0);
    X87_SinCosScale(angle, speed, &x, &y);
    enemy->move.delta.x = x * frames;
    speed = EnemyEcl_GetFloatArg(enemy, instr, 3);
    frames = (float)EnemyEcl_GetIntArg(enemy, instr, 0);
    X87_SinCosScale(angle, speed, &x, &y);
    enemy->move.delta.y = y * frames;
    enemy->move.delta.z = 0.0f;
    enemy->move.start = enemy->move.pos;
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->flags.ease = (ENEMY_EASE)(EnemyEcl_GetIntArg(enemy, instr, 1) & 7);
    enemy->flags.move = ENEMY_MOVE_TO;
    if (enemy->flags.mirrored) {
        enemy->move.delta.x = -enemy->move.delta.x;
    }
}

static void M_SetMoveTimer(
    ENEMY *const enemy, const ECL_INSTR *const instr, const ENEMY_MOVE move)
{
    enemy->flags.move = move;
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
}

ECL_STEP EnemyEcl_MoveTo(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const VEC3 target = {
        EnemyEcl_GetFloatArg(enemy, instr, 2),
        EnemyEcl_GetFloatArg(enemy, instr, 3),
        EnemyEcl_GetFloatArg(enemy, instr, 4),
    };
    enemy->move.delta = Vec3_Sub(target, enemy->move.pos);
    enemy->move.start = enemy->move.pos;
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->flags.ease = (ENEMY_EASE)(EnemyEcl_GetIntArg(enemy, instr, 1) & 7);
    enemy->flags.move = ENEMY_MOVE_TO;
    enemy->move.velocity = (VEC3) {};
    if (enemy->flags.mirrored) {
        enemy->move.delta.x = -enemy->move.delta.x;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetPos(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.pos.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->move.pos.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->move.pos.z = EnemyEcl_GetFloatArg(enemy, instr, 2);
    Enemy_ClampPos(enemy);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.velocity.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->move.velocity.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->move.velocity.z = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->move.angle =
        X87_Atan2(enemy->move.velocity.y, enemy->move.velocity.x);
    enemy->flags.move = ENEMY_MOVE_VELOCITY;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetAngularVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AimAtPlayer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angle = Player_GetAngleFrom(enemy->move.pos)
        + EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->move.speed = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetSpeed(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.speed = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetAcceleration(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.acceleration = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_TimeAngleMove(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetMoveTimer(enemy, instr, ENEMY_MOVE_ANGLE);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_TimeCircleMove(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetMoveTimer(enemy, instr, ENEMY_MOVE_CIRCLE);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_TimeMoveTo(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetMoveTimer(enemy, instr, ENEMY_MOVE_TO);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) <= 0) {
        enemy->move.angle =
            Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 2), 0.0f);
        enemy->move.speed = EnemyEcl_GetFloatArg(enemy, instr, 3);
        M_SetMoveTimer(enemy, instr, ENEMY_MOVE_ANGLE);
    } else {
        M_StartAngleMove(enemy, instr);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveCircle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->move.start.x = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->move.start.y = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->move.start.z = EnemyEcl_GetFloatArg(enemy, instr, 3);
    enemy->move.circle.angle = EnemyEcl_GetFloatArg(enemy, instr, 4);
    enemy->move.circle.angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 5);
    enemy->move.circle.radius = EnemyEcl_GetFloatArg(enemy, instr, 6);
    enemy->move.circle.radius_velocity = EnemyEcl_GetFloatArg(enemy, instr, 7);
    enemy->flags.move = ENEMY_MOVE_CIRCLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetCircleRadius(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.circle.radius = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->move.circle.radius_velocity = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetCircleAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.circle.angle = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->move.circle.angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.bounds_min.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->move.bounds_min.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->move.bounds_max.x = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->move.bounds_max.y = EnemyEcl_GetFloatArg(enemy, instr, 3);
    enemy->flags.clamp_pos = true;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.clamp_pos = false;
    return ECL_STEP_NEXT;
}
