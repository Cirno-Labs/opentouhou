#include "th10/anm.h"
#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/player.h"

#include "core/base/assert.h"
#include "core/math/common.h"
#include "stg/angle.h"

#include <math.h>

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

// Turns angle as the enemy's mirror image does, about the vertical.
static float M_Mirror(const float angle)
{
    return M_Normalize(MATH_HALF_PI - M_Normalize(angle - MATH_HALF_PI));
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
            angle = M_Mirror(angle);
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

// Eases the motion from where it is to x, y, operands 2 and 3, over
// operand 0 frames along mode 1, an ANM_EASE, at z 0, and ends its orbit.
// An unset operand keeps that coordinate.
ECL_STEP EnemyEcl_MovePosTime(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const bool absolute = instr->opcode == ECL_OP_MOVE_POS_TIME_ABS;
    ENEMY_MOTION *const motion = M_Motion(enemy, absolute);
    ANM_INTERP_FLOAT *const path =
        absolute ? &enemy->abs_path : &enemy->rel_path;
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 3);
    const int32_t end_time = EnemyEcl_GetIntArg(enemy, instr, 0);
    const ANM_EASE mode = (ANM_EASE)EnemyEcl_GetIntArg(enemy, instr, 1);
    const float start[3] = { motion->pos.x, motion->pos.y, motion->pos.z };
    const float goal[3] = {
        M_IsSet(x) ? x : motion->pos.x,
        M_IsSet(y) ? y : motion->pos.y,
        0.0f,
    };
    Anm_StartInterp(path, end_time, mode, start, goal, 3);
    motion->orbit = false;
    return ECL_STEP_NEXT;
}

// Starts the heading of the motion from its angle and speed to angle and
// speed, so as to turn the short way, and ends its orbit.
static void M_StartHeading(
    ENEMY *const enemy, const bool absolute, const int32_t end_time,
    const ANM_EASE mode, float from_angle, const float from_speed,
    float to_angle, const float to_speed)
{
    if (fabsf(from_angle - to_angle) >= MATH_PI) {
        if (from_angle < to_angle) {
            from_angle += MATH_TWO_PI;
        } else {
            to_angle += MATH_TWO_PI;
        }
    }
    const float start[2] = { from_angle, from_speed };
    const float goal[2] = { to_angle, to_speed };
    ANM_INTERP_FLOAT *const heading =
        absolute ? &enemy->abs_heading : &enemy->rel_heading;
    Anm_StartInterp(heading, end_time, mode, start, goal, 2);
    M_Motion(enemy, absolute)->orbit = false;
}

// Eases the angle and speed of the motion to operands 2 and 3 over operand
// 0 frames along mode 1, the angle mirrored for a mirrored enemy. An unset
// operand keeps that value. With ANM_EASE_ADD, the operands are the steps
// added every frame instead, unset ones 0 and the angle not mirrored.
ECL_STEP EnemyEcl_MoveVelTime(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const bool absolute = instr->opcode == ECL_OP_MOVE_VEL_TIME_ABS;
    const ENEMY_MOTION *const motion = M_Motion(enemy, absolute);
    const float angle = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float speed = EnemyEcl_GetFloatArg(enemy, instr, 3);
    const ANM_EASE mode = (ANM_EASE)EnemyEcl_GetIntArg(enemy, instr, 1);
    float to_angle = M_IsSet(angle) ? angle : 0.0f;
    float to_speed = M_IsSet(speed) ? speed : 0.0f;
    if (mode != ANM_EASE_ADD) {
        to_angle = motion->angle;
        if (M_IsSet(angle)) {
            to_angle =
                (enemy->flags & ENEMY_FLAG_MIRRORED) ? M_Mirror(angle) : angle;
        }
        to_speed = M_IsSet(speed) ? speed : motion->speed;
    }
    const int32_t end_time = EnemyEcl_GetIntArg(enemy, instr, 0);
    M_StartHeading(
        enemy, absolute, end_time, mode, motion->angle, motion->speed, to_angle,
        to_speed);
    return ECL_STEP_NEXT;
}

// Sets the motion off at speed operand 2, slowing to 0 over operand 0
// frames along mode 1, at a random angle: away from the side of the bounds
// (ecl SET_BOUNDS) that the enemy is in the outer quarter of, else towards
// the player's side, and down or up out of the outer quarters of their
// height.
ECL_STEP EnemyEcl_MoveRandom(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const VEC3 pos = enemy->final.pos;
    const VEC2 center = enemy->limit_center;
    const VEC2 size = enemy->limit_size;
    float angle = 0.0f;
    if (center.x - size.x * 0.25f > pos.x) {
        angle = Anm_EffectRandomF32Signed() * MATH_PI_RATIO(1, 3);
    } else if (size.x * 0.25f + center.x < pos.x) {
        angle = M_Normalize(
            Anm_EffectRandomF32Signed() * MATH_PI * 0.33333334f + MATH_PI);
    } else if (pos.x < g_Player->pos.x) {
        angle = Anm_EffectRandomF32Signed() * MATH_HALF_PI;
    } else {
        angle =
            M_Normalize(Anm_EffectRandomF32Signed() * MATH_PI * 0.5f + MATH_PI);
    }
    if (center.y - size.y * 0.25f > pos.y) {
        angle = fabsf(angle);
    } else if (size.y * 0.25f + center.y < pos.y) {
        angle = -fabsf(angle);
    }
    const bool absolute = instr->opcode == ECL_OP_MOVE_RANDOM_ABS;
    const ANM_EASE mode = (ANM_EASE)EnemyEcl_GetIntArg(enemy, instr, 1);
    const float speed = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const int32_t end_time = EnemyEcl_GetIntArg(enemy, instr, 0);
    const float start[2] = { angle, speed };
    const float goal[2] = { angle, 0.0f };
    ANM_INTERP_FLOAT *const heading =
        absolute ? &enemy->abs_heading : &enemy->rel_heading;
    Anm_StartInterp(heading, end_time, mode, start, goal, 2);
    M_Motion(enemy, absolute)->orbit = false;
    return ECL_STEP_NEXT;
}

// Sets the motion orbiting: its angle, its turn per frame, its radius and
// the radius's step per frame, operands 0 to 3. An unset operand keeps that
// value. The centre is where the motion is, unless it already orbits.
ECL_STEP EnemyEcl_MoveCircle(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    ENEMY_MOTION *const motion =
        M_Motion(enemy, instr->opcode == ECL_OP_MOVE_ORBIT_ABS);
    const float angle = EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float turn = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float radius = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float radius_step = EnemyEcl_GetFloatArg(enemy, instr, 3);
    if (!motion->orbit) {
        motion->velocity = motion->pos;
    }
    if (M_IsSet(angle)) {
        motion->angle = M_Normalize(angle);
    }
    if (M_IsSet(turn)) {
        motion->speed = turn;
    }
    if (M_IsSet(radius)) {
        motion->radius = radius;
    }
    if (M_IsSet(radius_step)) {
        motion->radius_step = radius_step;
    }
    motion->orbit = true;
    return ECL_STEP_NEXT;
}

// Sets the motion orbiting around where it is, and eases its angle and
// turn to operands 2 and 3, and its radius and the radius's step to
// operands 4 and 5, over operand 0 frames along mode 1. An unset operand
// keeps that value.
ECL_STEP EnemyEcl_MoveCircleTime(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const bool absolute = instr->opcode == ECL_OP_MOVE_ORBIT_TIME_ABS;
    ENEMY_MOTION *const motion = M_Motion(enemy, absolute);
    const float angle = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float turn = EnemyEcl_GetFloatArg(enemy, instr, 3);
    const float radius = EnemyEcl_GetFloatArg(enemy, instr, 4);
    const float radius_step = EnemyEcl_GetFloatArg(enemy, instr, 5);
    const float heading_goal[2] = {
        M_IsSet(angle) ? angle : motion->angle,
        M_IsSet(turn) ? turn : motion->speed,
    };
    const float heading_start[2] = { motion->angle, motion->speed };
    const float orbit_goal[2] = {
        M_IsSet(radius) ? radius : motion->radius,
        M_IsSet(radius_step) ? radius_step : motion->radius_step,
    };
    const float orbit_start[2] = { motion->radius, motion->radius_step };
    const int32_t end_time = EnemyEcl_GetIntArg(enemy, instr, 0);
    const ANM_EASE mode = (ANM_EASE)EnemyEcl_GetIntArg(enemy, instr, 1);
    Anm_StartInterp(
        absolute ? &enemy->abs_heading : &enemy->rel_heading, end_time, mode,
        heading_start, heading_goal, 2);
    Anm_StartInterp(
        absolute ? &enemy->abs_orbit : &enemy->rel_orbit, end_time, mode,
        orbit_start, orbit_goal, 2);
    motion->velocity = motion->pos;
    motion->orbit = true;
    return ECL_STEP_NEXT;
}
