#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/player.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

// Opcode 67 turns away from the bounds within these margins.
#define M_BOUNDS_MARGIN_X 96.0f
#define M_BOUNDS_MARGIN_Y 48.0f

// Opcode 137 aims left of these x when Aya is left of the enemy.
#define M_SIDE_LEFT_X 96.0f
#define M_SIDE_RIGHT_X 288.0f

static float M_Speed(void)
{
    return GameTime_GetSpeed();
}

static VEC3 M_Polar(const float angle, const float length)
{
    VEC3 v = { 0 };
    X87_SinCosScale(angle, length, &v.x, &v.y);
    return v;
}

static void M_StartMove(
    ENEMY *const enemy, const VEC3 delta, const VEC3 origin,
    const int32_t duration, const int32_t ease)
{
    enemy->move_delta = delta;
    enemy->move_origin = origin;
    FrameTimer_Set(&enemy->move_timer, duration);
    enemy->move_duration = duration;
    enemy->flags.move_ease = (ECL_EASE)(ease & 7);
    enemy->flags.move = ENEMY_MOVE_TO;
    if (enemy->flags.mirrored) {
        enemy->move_delta.x = -enemy->move_delta.x;
    }
}

// Starts a move along angle by word speed_word a frame for word 0
// frames, eased by word 1.
static void M_StartPolarMove(
    ENEMY *const enemy, const ECL_INSTR *const instr, const float angle,
    const int32_t speed_word)
{
    const float speed = EnemyEcl_GetFloatArg(enemy, instr, speed_word);
    const int32_t duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    VEC3 delta = { 0 };
    X87_SinCosScale2(angle, speed, (float)duration, &delta.x, &delta.y);
    const int32_t ease = EnemyEcl_GetIntArg(enemy, instr, 1);
    M_StartMove(enemy, delta, enemy->world_pos, duration, ease);
}

static void M_StartPolar(
    ENEMY *const enemy, const float angle, const float speed)
{
    enemy->angle = angle;
    enemy->speed = speed;
    enemy->flags.move = ENEMY_MOVE_POLAR;
    enemy->move_duration = 0;
    FrameTimer_Set(&enemy->move_timer, 0);
}

static void M_StartOrbit(ENEMY *const enemy, const int32_t duration)
{
    FrameTimer_Set(&enemy->move_timer, duration);
    enemy->move_duration = duration;
    enemy->flags.move = ENEMY_MOVE_ORBIT;
}

// Counts down a timed move, which ends in ENEMY_MOVE_VELOCITY.
static void M_CountDown(ENEMY *const enemy)
{
    if (enemy->move_duration <= 0) {
        return;
    }
    FrameTimer_Advance(&enemy->move_timer, -1.0f, M_Speed());
    if (enemy->move_timer.current <= 0) {
        enemy->flags.move = ENEMY_MOVE_VELOCITY;
    }
}

static float M_Ease(const ECL_EASE ease, float t)
{
    switch (ease) {
    case ECL_EASE_IN_QUADRATIC:
        return t * t;
    case ECL_EASE_IN_CUBIC:
        return t * t * t;
    case ECL_EASE_IN_QUARTIC:
        return t * t * t * t;
    case ECL_EASE_OUT_QUADRATIC:
        t = 1.0f - t;
        return 1.0f - t * t;
    case ECL_EASE_OUT_CUBIC:
        t = 1.0f - t;
        return 1.0f - t * t * t;
    case ECL_EASE_OUT_QUARTIC:
        t = 1.0f - t;
        return 1.0f - t * t * t * t;
    default:
        return t;
    }
}

static void M_MoveTo(ENEMY *const enemy)
{
    FrameTimer_Advance(&enemy->move_timer, -1.0f, M_Speed());
    // The fraction of the timer counts: at half speed the move eases
    // every frame, not every other one.
    float t = 1.0f - enemy->move_timer.elapsed / (float)enemy->move_duration;
    if (t < 0.0f) {
        t = 0.0f;
    }
    t = M_Ease(enemy->flags.move_ease, t);
    const VEC3 goal =
        Vec3_Add(enemy->move_origin, Vec3_Scale(enemy->move_delta, t));
    enemy->velocity = Vec3_Sub(goal, enemy->pos);
    if (enemy->flags.mirrored) {
        enemy->velocity.x = -enemy->velocity.x;
    }
    enemy->angle = X87_Atan2(enemy->velocity.y, enemy->velocity.x);
    if (enemy->move_timer.current <= 0) {
        enemy->flags.move = ENEMY_MOVE_VELOCITY;
        enemy->pos = Vec3_Add(enemy->move_origin, enemy->move_delta);
        enemy->velocity = (VEC3) { 0 };
    }
}

void EnemyEcl_UpdateMovement(ENEMY *const enemy)
{
    switch (enemy->flags.move) {
    case ENEMY_MOVE_ORBIT: {
        const float speed = M_Speed();
        enemy->orbit_angle = Angle_AddNormalizeWide(
            enemy->orbit_angle, speed * enemy->orbit_angular_velocity);
        enemy->orbit_radius += speed * enemy->radial_velocity;
        const VEC3 arm = M_Polar(enemy->orbit_angle, enemy->orbit_radius);
        enemy->velocity.x = arm.x + enemy->move_origin.x - enemy->pos.x;
        enemy->velocity.y = arm.y + enemy->move_origin.y - enemy->pos.y;
        enemy->angle = X87_Atan2(enemy->velocity.y, enemy->velocity.x);
        M_CountDown(enemy);
        break;
    }
    case ENEMY_MOVE_POLAR: {
        const float speed = M_Speed();
        enemy->angle = Angle_AddNormalizeWide(
            enemy->angle, speed * enemy->angular_velocity);
        enemy->speed += speed * enemy->acceleration;
        enemy->velocity = M_Polar(enemy->angle, enemy->speed);
        M_CountDown(enemy);
        break;
    }
    case ENEMY_MOVE_TO:
        M_MoveTo(enemy);
        break;
    default:
        break;
    }
}

void EnemyEcl_ApplyVelocity(ENEMY *const enemy)
{
    const float speed = M_Speed();
    enemy->pos_delta = Vec3_Sub(enemy->pos, enemy->prev_pos);
    enemy->prev_pos = enemy->pos;
    if (enemy->flags.mirrored) {
        enemy->pos.x -= speed * enemy->velocity.x;
    } else {
        enemy->pos.x += speed * enemy->velocity.x;
    }
    enemy->pos.y += speed * enemy->velocity.y;
    enemy->pos.z += speed * enemy->velocity.z;
}

void EnemyEcl_ClampPos(ENEMY *const enemy)
{
    if (!enemy->flags.bounded) {
        return;
    }
    VEC3 *const pos = &enemy->pos;
    if (pos->x < enemy->bounds_min.x) {
        pos->x = enemy->bounds_min.x;
    } else if (pos->x > enemy->bounds_max.x) {
        pos->x = enemy->bounds_max.x;
    }
    if (pos->y < enemy->bounds_min.y) {
        pos->y = enemy->bounds_min.y;
    } else if (pos->y > enemy->bounds_max.y) {
        pos->y = enemy->bounds_max.y;
    }
}

ECL_STEP EnemyEcl_SetPos(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->pos.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->pos.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->pos.z = 0.0f;
    EnemyEcl_ClampPos(enemy);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveTo(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 3);
    const VEC3 delta = Vec3_Sub((VEC3) { x, y, 0.0f }, enemy->world_pos);
    const int32_t duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t ease = EnemyEcl_GetIntArg(enemy, instr, 1);
    enemy->velocity = (VEC3) { 0 };
    M_StartMove(enemy, delta, enemy->pos, duration, ease);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetMotion(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float angle =
        Angle_AddNormalizeWide(EnemyEcl_GetFloatArg(enemy, instr, 0), 0.0f);
    M_StartPolar(enemy, angle, EnemyEcl_GetFloatArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float angle =
        Angle_AddNormalizeWide(EnemyEcl_GetFloatArg(enemy, instr, 2), 0.0f);
    if (EnemyEcl_GetIntArg(enemy, instr, 0) > 0) {
        M_StartPolarMove(enemy, instr, angle, 3);
    } else {
        M_StartPolar(enemy, angle, EnemyEcl_GetFloatArg(enemy, instr, 3));
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveAtPlayer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t duration = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (duration > 0) {
        const float angle =
            Angle_AddNormalizeWide(EnemyEcl_GetFloatArg(enemy, instr, 2), 0.0f);
        M_StartPolarMove(enemy, instr, angle, 3);
        return ECL_STEP_NEXT;
    }
    const float aim = Player_AngleFrom(enemy->pos);
    const float angle =
        Angle_AddNormalizeWide(EnemyEcl_GetFloatArg(enemy, instr, 2), aim);
    M_StartPolar(enemy, angle, EnemyEcl_GetFloatArg(enemy, instr, 3));
    FrameTimer_Set(&enemy->move_timer, duration);
    enemy->move_duration = duration;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AimAtPlayer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float aim = Player_AngleFrom(enemy->pos);
    enemy->angle =
        Angle_AddNormalizeWide(EnemyEcl_GetFloatArg(enemy, instr, 0), aim);
    enemy->speed = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

// Picks a random angle away from Aya, turned back from the bounds that
// the enemy is near.
static float M_AngleInBounds(const ENEMY *const enemy)
{
    const VEC3 pos = enemy->pos;
    float angle;
    if (g_Player->pos.x < pos.x) {
        angle = Angle_AddNormalizeWide(
            Random_F32InRange(MATH_HALF_PI) + MATH_PI_RATIO(3, 4), 0.0f);
    } else {
        angle = Random_F32InRange(MATH_HALF_PI) - MATH_QUARTER_PI;
    }
    if (pos.x < enemy->bounds_min.x + M_BOUNDS_MARGIN_X) {
        if (angle > MATH_HALF_PI) {
            angle = MATH_PI - angle;
        } else if (angle < -MATH_HALF_PI) {
            angle = -MATH_PI - angle;
        }
    }
    if (pos.x > enemy->bounds_max.x - M_BOUNDS_MARGIN_X) {
        if (angle < MATH_HALF_PI && angle >= 0.0f) {
            angle = MATH_PI - enemy->angle;
        } else if (angle > -MATH_HALF_PI && angle <= 0.0f) {
            angle = -MATH_PI - angle;
        }
    }
    if (pos.y < enemy->bounds_min.y + M_BOUNDS_MARGIN_Y && angle < 0.0f) {
        angle = -angle;
    }
    if (pos.y > enemy->bounds_max.y - M_BOUNDS_MARGIN_Y && angle > 0.0f) {
        angle = -angle;
    }
    return angle;
}

ECL_STEP EnemyEcl_RandomAngleInBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float angle = M_AngleInBounds(enemy);
    if (EnemyEcl_GetIntArg(enemy, instr, 0) > 0) {
        M_StartPolarMove(enemy, instr, angle, 2);
    } else {
        M_StartPolar(enemy, angle, EnemyEcl_GetFloatArg(enemy, instr, 2));
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetAngularVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->flags.move = ENEMY_MOVE_POLAR;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetAcceleration(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->acceleration = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->flags.move = ENEMY_MOVE_POLAR;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveCircle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    M_StartOrbit(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    enemy->move_origin.x = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->move_origin.y = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->orbit_angle = EnemyEcl_GetFloatArg(enemy, instr, 3);
    enemy->orbit_angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 4);
    enemy->orbit_radius = EnemyEcl_GetFloatArg(enemy, instr, 5);
    enemy->radial_velocity = EnemyEcl_GetFloatArg(enemy, instr, 6);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveCircleHere(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    M_StartOrbit(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    enemy->move_origin = enemy->pos;
    enemy->orbit_angle = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->orbit_angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->orbit_radius = 0.0f;
    enemy->radial_velocity = EnemyEcl_GetFloatArg(enemy, instr, 3);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_TimeCircleMove(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    M_StartOrbit(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    enemy->orbit_angular_velocity = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->radial_velocity = EnemyEcl_GetFloatArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->bounds_min.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->bounds_min.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->bounds_max.x = EnemyEcl_GetFloatArg(enemy, instr, 2);
    enemy->bounds_max.y = EnemyEcl_GetFloatArg(enemy, instr, 3);
    enemy->flags.bounded = true;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->flags.bounded = false;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomSideAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float x = enemy->pos.x;
    const bool left =
        (g_Player->pos.x < x && x > M_SIDE_LEFT_X) || x > M_SIDE_RIGHT_X;
    float angle;
    if (left) {
        angle = Angle_AddNormalizeWide(
            Random_F32() * MATH_HALF_PI + MATH_PI_RATIO(3, 4), 0.0f);
    } else {
        angle = Random_F32() * MATH_HALF_PI - MATH_QUARTER_PI;
    }
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = angle;
    return ECL_STEP_NEXT;
}
