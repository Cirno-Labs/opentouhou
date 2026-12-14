#include "th09/enemy/ecl/vars.h"
#include "th09/enemy/pool.h"
#include "th09/player.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

#define M_THREE_QUARTER_PI 2.3561945f
#define M_SIDE_MARGIN 96.0f
#define M_EDGE_MARGIN 48.0f
#define M_ROOM_WIDTH 384.0f
#define M_EASE_MASK 7

// Sets the move by angle and speed, untimed.
static void M_SetMotion(
    ENEMY *const enemy, const float angle, const float speed)
{
    enemy->move.angle = angle;
    enemy->move.speed = speed;
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    enemy->move.duration = 0;
    Timer_Set(&enemy->move.timer, 0);
}

// Moves for word 0 frames at angle, word speed_arg of instr giving the
// speed, from abs_pos as the decompilation has it.
static void M_MoveAngleTimed(
    ENEMY *const enemy, const ECL_INSTR *const instr, const float angle,
    const int32_t speed_arg)
{
    // The trig result is multiplied by the frames, then by the speed, at
    // extended precision; each component reads both operands again.
    float x = 0.0f;
    float y = 0.0f;
    float speed = EnemyEcl_GetFloatArg(enemy, instr, speed_arg);
    float frames = (float)EnemyEcl_GetIntArg(enemy, instr, 0);
    X87_SinCosScale2(angle, frames, speed, &x, &y);
    enemy->move.delta.x = x;
    speed = EnemyEcl_GetFloatArg(enemy, instr, speed_arg);
    frames = (float)EnemyEcl_GetIntArg(enemy, instr, 0);
    X87_SinCosScale2(angle, frames, speed, &x, &y);
    enemy->move.delta.y = y;
    enemy->move.delta.z = 0.0f;
    enemy->move.start = enemy->move.abs_pos;
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    const int32_t ease = EnemyEcl_GetIntArg(enemy, instr, 1) & M_EASE_MASK;
    enemy->flags.ease = (ENEMY_EASE)ease;
    enemy->flags.move = ENEMY_MOVE_TO;
}

// Moves as M_MoveAngleTimed at the angle of word 2 and the speed of word
// 3, mirrored.
static void M_MoveAngle(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const float angle =
        Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 2), 0.0f);
    M_MoveAngleTimed(enemy, instr, angle, 3);
    if (enemy->flags.mirrored) {
        enemy->move.delta.x = -enemy->move.delta.x;
    }
}

// Turns angle away from the top and bottom edges of the bounds.
static float M_AwayFromEdges(const ENEMY *const enemy, float angle)
{
    if (enemy->move.pos.y < enemy->move.bounds_min.y + M_EDGE_MARGIN
        && angle < 0.0f) {
        angle = -angle;
    }
    if (enemy->move.pos.y > enemy->move.bounds_max.y - M_EDGE_MARGIN
        && angle > 0.0f) {
        angle = -angle;
    }
    return angle;
}

// Moves at angle with the speed of word 2, for word 0 frames or untimed.
static void M_MoveRandom(
    ENEMY *const enemy, const ECL_INSTR *const instr, const float angle)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) <= 0) {
        M_SetMotion(enemy, angle, EnemyEcl_GetFloatArg(enemy, instr, 2));
    } else {
        M_MoveAngleTimed(enemy, instr, angle, 2);
    }
}

static float M_RandomLeftAngle(void)
{
    return Angle_AddNormalize(
        Random_F32InRange(MATH_HALF_PI) + M_THREE_QUARTER_PI, 0.0f);
}

static float M_RandomRightAngle(void)
{
    return Random_F32InRange(MATH_HALF_PI) - MATH_QUARTER_PI;
}

ECL_STEP EnemyEcl_SetPos(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.pos.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->move.pos.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->move.pos.z = 0.0f;
    Enemy_ClampPos(enemy);
    return ECL_STEP_NEXT;
}

// Moves to the point of words 2 and 3, measured from abs_pos and started
// at pos as the decompilation has it.
ECL_STEP EnemyEcl_MoveTo(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const VEC3 target = {
        EnemyEcl_GetFloatArg(enemy, instr, 2),
        EnemyEcl_GetFloatArg(enemy, instr, 3),
        0.0f,
    };
    enemy->move.delta = Vec3_Sub(target, enemy->move.abs_pos);
    enemy->move.start = enemy->move.pos;
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    const int32_t ease = EnemyEcl_GetIntArg(enemy, instr, 1) & M_EASE_MASK;
    enemy->flags.ease = (ENEMY_EASE)ease;
    enemy->flags.move = ENEMY_MOVE_TO;
    enemy->move.velocity = (VEC3) {};
    if (enemy->flags.mirrored) {
        enemy->move.delta.x = -enemy->move.delta.x;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetMotion(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float angle =
        Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 0), 0.0f);
    M_SetMotion(enemy, angle, EnemyEcl_GetFloatArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) > 0) {
        M_MoveAngle(enemy, instr);
        return ECL_STEP_NEXT;
    }
    const float angle =
        Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 2), 0.0f);
    M_SetMotion(enemy, angle, EnemyEcl_GetFloatArg(enemy, instr, 3));
    return ECL_STEP_NEXT;
}

// Picks a random angle towards the player's side, turned away from the
// bounds' sides and edges. Near the right side, an angle in the lower
// right quarter becomes pi minus the angle the enemy moved at.
ECL_STEP EnemyEcl_RandomAngleInBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    float angle = 0.0f;
    if (g_Players[enemy->side].pos.x < enemy->move.pos.x) {
        angle = M_RandomLeftAngle();
    } else {
        angle = M_RandomRightAngle();
    }
    if (enemy->move.pos.x < enemy->move.bounds_min.x + M_SIDE_MARGIN) {
        if (angle > MATH_HALF_PI) {
            angle = MATH_PI - angle;
        } else if (angle < -MATH_HALF_PI) {
            angle = -MATH_PI - angle;
        }
    }
    if (enemy->move.pos.x > enemy->move.bounds_max.x - M_SIDE_MARGIN) {
        if (angle < MATH_HALF_PI && angle >= 0.0f) {
            angle = MATH_PI - enemy->move.angle;
        } else if (angle > -MATH_HALF_PI && angle <= 0.0f) {
            angle = -MATH_PI - angle;
        }
    }
    M_MoveRandom(enemy, instr, M_AwayFromEdges(enemy, angle));
    return ECL_STEP_NEXT;
}

// Picks a random angle, three times in four towards the wider side of a
// room 384 wide around the player, else any angle; turned away from the
// bounds' edges.
ECL_STEP EnemyEcl_RandomAngleToRoom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float x = enemy->move.pos.x;
    const float player_x = g_Players[enemy->side].pos.x;
    float angle = 0.0f;
    if (Random_U32InRange(4) == 0) {
        angle = Random_F32SignedInRange(MATH_PI);
    } else if (player_x < x) {
        const float bound = player_x + M_ROOM_WIDTH;
        if (x - player_x < bound - x) {
            angle = M_RandomLeftAngle();
        } else {
            angle = Angle_AddNormalize(M_RandomRightAngle(), 0.0f);
        }
    } else {
        const float bound = player_x - M_ROOM_WIDTH;
        if (player_x - x < x - bound) {
            angle = M_RandomRightAngle();
        } else {
            angle = M_RandomLeftAngle();
        }
    }
    M_MoveRandom(enemy, instr, M_AwayFromEdges(enemy, angle));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AimAtPlayer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float offset = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->move.angle = Angle_AddNormalize(
        offset, Player_GetAngleFrom(enemy->side, enemy->move.pos));
    enemy->move.speed = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

// Moves as opcode 66, aimed at the player while untimed.
ECL_STEP EnemyEcl_MoveAtPlayer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) > 0) {
        M_MoveAngle(enemy, instr);
        return ECL_STEP_NEXT;
    }
    const float offset = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->move.angle = Angle_AddNormalize(
        offset, Player_GetAngleFrom(enemy->side, enemy->move.pos));
    enemy->move.speed = EnemyEcl_GetFloatArg(enemy, instr, 3);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetAngularVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 0);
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

ECL_STEP EnemyEcl_MoveCircle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->move.start.x = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->move.start.y = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->move.circle.angle = EnemyEcl_GetFloatArg(enemy, instr, 3);
    enemy->move.circle.angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 4);
    enemy->move.circle.radius = EnemyEcl_GetFloatArg(enemy, instr, 5);
    enemy->move.circle.radius_velocity = EnemyEcl_GetFloatArg(enemy, instr, 6);
    enemy->flags.move = ENEMY_MOVE_CIRCLE;
    return ECL_STEP_NEXT;
}

// Circles around pos from radius 0.
ECL_STEP EnemyEcl_MoveCircleHere(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->move.start = enemy->move.pos;
    enemy->move.circle.angle = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->move.circle.angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->move.circle.radius = 0.0f;
    enemy->move.circle.radius_velocity = EnemyEcl_GetFloatArg(enemy, instr, 3);
    enemy->flags.move = ENEMY_MOVE_CIRCLE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_TimeCircleMove(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    Timer_Set(&enemy->move.timer, enemy->move.duration);
    enemy->move.circle.angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->move.circle.radius_velocity = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->flags.move = ENEMY_MOVE_CIRCLE;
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
