#include "th07/enemy/ecl/vars.h"
#include "th07/enemy/enemy.h"
#include "th07/player.h"

#include "core/math/x87.h"
#include "stg/angle.h"

static void M_StartAngleMove(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const float angle =
        Angle_AddNormalize(Ecl_GetFloatArg(enemy, instr, 2), 0.0f);
    // Each product rounds once: the trig result stays at extended
    // precision into the first multiply.
    float x;
    float y;
    float speed = Ecl_GetFloatArg(enemy, instr, 3);
    float frames = (float)Ecl_GetIntArg(enemy, instr, 0);
    X87_SinCosScale(angle, speed, &x, &y);
    enemy->move.delta.x = x * frames;
    speed = Ecl_GetFloatArg(enemy, instr, 3);
    frames = (float)Ecl_GetIntArg(enemy, instr, 0);
    X87_SinCosScale(angle, speed, &x, &y);
    enemy->move.delta.y = y * frames;
    enemy->move.delta.z = 0.0f;
    enemy->move.start = enemy->move.pos;
    enemy->move.duration = Ecl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->flags.ease = (ENEMY_EASE)(Ecl_GetIntArg(enemy, instr, 1) & 7);
    enemy->flags.move = ENEMY_MOVE_TO;
    if (enemy->flags.mirrored) {
        enemy->move.delta.x = -enemy->move.delta.x;
    }
}

static void M_SetMoveTimer(
    ENEMY *const enemy, const ECL_INSTR *const instr, const ENEMY_MOVE move)
{
    enemy->flags.move = move;
    enemy->move.duration = Ecl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
}

ECL_STEP Ecl_MoveTo(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const VEC3 target = {
        Ecl_GetFloatArg(enemy, instr, 2),
        Ecl_GetFloatArg(enemy, instr, 3),
        Ecl_GetFloatArg(enemy, instr, 4),
    };
    enemy->move.delta = Vec3_Sub(target, enemy->move.pos);
    enemy->move.start = enemy->move.pos;
    enemy->move.duration = Ecl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->flags.ease = (ENEMY_EASE)(Ecl_GetIntArg(enemy, instr, 1) & 7);
    enemy->flags.move = ENEMY_MOVE_TO;
    enemy->move.velocity = (VEC3) {};
    if (enemy->flags.mirrored) {
        enemy->move.delta.x = -enemy->move.delta.x;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetPos(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.pos.x = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->move.pos.y = Ecl_GetFloatArg(enemy, instr, 1);
    enemy->move.pos.z = Ecl_GetFloatArg(enemy, instr, 2);
    Enemy_ClampPos(enemy);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.velocity.x = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->move.velocity.y = Ecl_GetFloatArg(enemy, instr, 1);
    enemy->move.velocity.z = Ecl_GetFloatArg(enemy, instr, 2);
    enemy->move.angle =
        X87_Atan2(enemy->move.velocity.y, enemy->move.velocity.x);
    enemy->flags.move = ENEMY_MOVE_VELOCITY;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetAngularVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angular_velocity = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_AimAtPlayer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angle =
        Player_AngleFrom(enemy->move.pos) + Ecl_GetFloatArg(enemy, instr, 0);
    enemy->move.speed = Ecl_GetFloatArg(enemy, instr, 1);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetSpeed(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.speed = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetAcceleration(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.acceleration = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_TimeAngleMove(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetMoveTimer(enemy, instr, ENEMY_MOVE_ANGLE);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_TimeCircleMove(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetMoveTimer(enemy, instr, ENEMY_MOVE_CIRCLE);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_TimeMoveTo(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetMoveTimer(enemy, instr, ENEMY_MOVE_TO);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_MoveAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (Ecl_GetIntArg(enemy, instr, 0) <= 0) {
        enemy->move.angle =
            Angle_AddNormalize(Ecl_GetFloatArg(enemy, instr, 2), 0.0f);
        enemy->move.speed = Ecl_GetFloatArg(enemy, instr, 3);
        M_SetMoveTimer(enemy, instr, ENEMY_MOVE_ANGLE);
    } else {
        M_StartAngleMove(enemy, instr);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_MoveCircle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.duration = Ecl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->move.start.x = Ecl_GetFloatArg(enemy, instr, 1);
    enemy->move.start.y = Ecl_GetFloatArg(enemy, instr, 2);
    enemy->move.start.z = Ecl_GetFloatArg(enemy, instr, 3);
    enemy->move.circle.angle = Ecl_GetFloatArg(enemy, instr, 4);
    enemy->move.circle.angular_velocity = Ecl_GetFloatArg(enemy, instr, 5);
    enemy->move.circle.radius = Ecl_GetFloatArg(enemy, instr, 6);
    enemy->move.circle.radius_velocity = Ecl_GetFloatArg(enemy, instr, 7);
    enemy->flags.move = ENEMY_MOVE_CIRCLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetCircleRadius(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.circle.radius = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->move.circle.radius_velocity = Ecl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetCircleAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.circle.angle = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->move.circle.angular_velocity = Ecl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.bounds_min.x = Ecl_GetFloatArg(enemy, instr, 0);
    enemy->move.bounds_min.y = Ecl_GetFloatArg(enemy, instr, 1);
    enemy->move.bounds_max.x = Ecl_GetFloatArg(enemy, instr, 2);
    enemy->move.bounds_max.y = Ecl_GetFloatArg(enemy, instr, 3);
    enemy->flags.clamp_pos = true;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_ClearBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.clamp_pos = false;
    return ECL_STEP_NEXT;
}
