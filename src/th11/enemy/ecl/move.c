#include "th11/angle.h"
#include "th11/enemy/ecl/host.h"
#include "th11/player/character.h"
#include "th11/random.h"

#include "core/base/assert.h"
#include "core/math/common.h"

#include <string.h>

static bool M_Present(const float value)
{
    return value > -999999.0;
}

static float M_Real(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetFloatArg(&enemy->script, instr, n);
}

static int32_t M_Integer(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetIntArg(&enemy->script, instr, n);
}

static float M_Mirror(const float value)
{
    const float difference = (float)(value - (double)MATH_HALF_PI);
    const float wrapped = Angle_Normalize(difference);
    return Angle_Normalize((float)((double)MATH_HALF_PI - wrapped));
}

static void M_Select(float *const destination, const float value)
{
    if (M_Present(value)) {
        *destination = value;
    }
}

static float M_RandomAngle(void)
{
    return (float)(Random_F32Signed() * (double)MATH_PI);
}

static void M_StartPair(
    ENEMY_PAIR *const pair, const VEC2 start, const VEC2 goal,
    const int32_t frames, const int32_t mode)
{
    memset(pair, 0, sizeof(*pair));
    pair->start = start;
    pair->goal = goal;
    pair->end_time = frames;
    pair->mode = mode;
    FrameTimer_Reset(&pair->timer);
}

ECL_STEP EnemyEcl_ExecuteMove(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t opcode = instr->opcode;
    ENEMY_MOTION *motion = &enemy->abs;
    ANM_INTERP_FLOAT *path = &enemy->abs_path;
    ENEMY_PAIR *heading = &enemy->pairs[ENEMY_PAIR_ABS_HEADING];
    ENEMY_PAIR *radial = &enemy->pairs[ENEMY_PAIR_ABS_ORBIT];
    ENEMY_PAIR *ellipse = &enemy->pairs[ENEMY_PAIR_ABS_ELLIPSE];
    switch (opcode) {
    case ECL_OP_MOVE_POS_REL:
    case ECL_OP_MOVE_POS_TIME_REL:
    case ECL_OP_MOVE_VEL_REL:
    case ECL_OP_MOVE_VEL_TIME_REL:
    case ECL_OP_MOVE_ORBIT_REL:
    case ECL_OP_MOVE_ORBIT_TIME_REL:
    case ECL_OP_MOVE_RANDOM_REL:
    case ECL_OP_MOVE_TO_BOSS_REL:
    case ECL_OP_MOVE_ADD_REL:
    case ECL_OP_MOVE_ORIGIN_REL:
    case ECL_OP_MOVE_ELLIPSE_REL:
    case ECL_OP_MOVE_ELLIPSE_TIME_REL:
    case ECL_OP_MOVE_POS_HERMITE_REL:
        motion = &enemy->rel;
        path = &enemy->rel_path;
        heading = &enemy->pairs[ENEMY_PAIR_REL_HEADING];
        radial = &enemy->pairs[ENEMY_PAIR_REL_ORBIT];
        ellipse = &enemy->pairs[ENEMY_PAIR_REL_ELLIPSE];
        break;
    }
    switch (opcode) {
    case ECL_OP_MOVE_POS_ABS:
    case ECL_OP_MOVE_POS_REL: {
        const float x = M_Real(enemy, instr, 0);
        const float y = M_Real(enemy, instr, 1);
        M_Select(&motion->pos.x, x);
        M_Select(&motion->pos.y, y);
        motion->flags &= ~(uint32_t)ENEMY_MOTION_ORBIT;
        enemy->final.pos = Vec3_Add(enemy->abs.pos, enemy->rel.pos);
        Enemy_UpdatePosition(enemy);
        break;
    }
    case ECL_OP_MOVE_ADD_ABS:
    case ECL_OP_MOVE_ADD_REL: {
        const float x = M_Real(enemy, instr, 0);
        const float y = M_Real(enemy, instr, 1);
        const float z = M_Real(enemy, instr, 2);
        motion->pos.x = (float)((double)motion->pos.x + x);
        motion->pos.y = (float)((double)motion->pos.y + y);
        motion->pos.z = z + motion->pos.z;
        Enemy_UpdatePosition(enemy);
        break;
    }
    case ECL_OP_MOVE_POS_TIME_ABS:
    case ECL_OP_MOVE_POS_TIME_REL:
    case ECL_OP_MOVE_POS_HERMITE_ABS:
    case ECL_OP_MOVE_POS_HERMITE_REL: {
        const bool hermite = opcode == ECL_OP_MOVE_POS_HERMITE_ABS
            || opcode == ECL_OP_MOVE_POS_HERMITE_REL;
        const float x = M_Real(enemy, instr, hermite ? 3 : 2);
        const float y = M_Real(enemy, instr, hermite ? 4 : 3);
        const VEC3 goal = {
            M_Present(x) ? x : motion->pos.x,
            M_Present(y) ? y : motion->pos.y,
            0.0f,
        };
        VEC3 control = {};
        VEC3 velocity = {};
        if (hermite) {
            control.x = M_Real(enemy, instr, 1);
            control.y = M_Real(enemy, instr, 2);
            velocity.x = M_Real(enemy, instr, 5);
            velocity.y = M_Real(enemy, instr, 6);
        }
        const int32_t frames = M_Integer(enemy, instr, 0);
        const int32_t mode = hermite ? 8 : M_Integer(enemy, instr, 1);
        Anm_StartInterp(path, frames, mode, &motion->pos.x, &goal.x, 3);
        memcpy(path->control, &control.x, sizeof(control));
        memcpy(path->velocity, &velocity.x, sizeof(velocity));
        motion->flags &= ~(uint32_t)ENEMY_MOTION_ORBIT;
        break;
    }
    case ECL_OP_MOVE_VEL_ABS:
    case ECL_OP_MOVE_VEL_REL: {
        float angle = M_Real(enemy, instr, 0);
        const float speed = M_Real(enemy, instr, 1);
        if (M_Present(angle)) {
            if ((enemy->flags & ENEMY_FLAG_MIRRORED) != 0) {
                angle = M_Mirror(angle);
            }
            motion->angle = Angle_Normalize(angle);
        }
        M_Select(&motion->speed, speed);
        motion->flags &= ~(uint32_t)ENEMY_MOTION_ORBIT;
        break;
    }
    case ECL_OP_MOVE_VEL_TIME_ABS:
    case ECL_OP_MOVE_VEL_TIME_REL: {
        const float angle = M_Real(enemy, instr, 2);
        const float speed = M_Real(enemy, instr, 3);
        const int32_t mode = M_Integer(enemy, instr, 1);
        VEC2 goal = {};
        if (mode == 7) {
            goal.x = M_Present(angle) ? angle : 0.0f;
            goal.y = M_Present(speed) ? speed : 0.0f;
        } else {
            if (M_Present(angle)) {
                goal.x = (enemy->flags & ENEMY_FLAG_MIRRORED) != 0
                    ? M_Mirror(angle)
                    : angle;
            } else {
                goal.x = motion->angle;
            }
            goal.y = M_Present(speed) ? speed : motion->speed;
        }
        VEC2 start = { motion->angle, motion->speed };
        if ((double)MATH_PI <= Math_Abs(start.x - goal.x)) {
            if (start.x < goal.x) {
                start.x = (float)(start.x + (double)MATH_TWO_PI);
            } else {
                goal.x = (float)(goal.x + (double)MATH_TWO_PI);
            }
        }
        const int32_t frames = M_Integer(enemy, instr, 0);
        M_StartPair(heading, start, goal, frames, mode);
        motion->flags &= ~(uint32_t)ENEMY_MOTION_ORBIT;
        break;
    }
    case ECL_OP_MOVE_ORIGIN_ABS:
    case ECL_OP_MOVE_ORIGIN_REL: {
        const float x = M_Real(enemy, instr, 0);
        const float y = M_Real(enemy, instr, 1);
        M_Select(&motion->velocity.x, x);
        M_Select(&motion->velocity.y, y);
        Enemy_PlaceMotion(motion);
        Enemy_UpdatePosition(enemy);
        motion = &enemy->rel;
        [[fallthrough]];
    }
    case ECL_OP_MOVE_ORBIT_ABS:
    case ECL_OP_MOVE_ORBIT_REL:
    case ECL_OP_MOVE_ELLIPSE_ABS:
    case ECL_OP_MOVE_ELLIPSE_REL: {
        const float angle = M_Real(enemy, instr, 0);
        const float speed = M_Real(enemy, instr, 1);
        const float radius = M_Real(enemy, instr, 2);
        const float radius_step = M_Real(enemy, instr, 3);
        const bool elliptical =
            opcode != ECL_OP_MOVE_ORBIT_ABS && opcode != ECL_OP_MOVE_ORBIT_REL;
        float tilt = -999999.0f;
        float ratio = -999999.0f;
        if (elliptical) {
            tilt = M_Real(enemy, instr, 4);
            ratio = M_Real(enemy, instr, 5);
        }
        if ((motion->flags & ENEMY_MOTION_ORBIT) == 0) {
            motion->velocity = motion->pos;
        }
        if (M_Present(angle)) {
            motion->angle = Angle_Normalize(angle);
        }
        M_Select(&motion->speed, speed);
        M_Select(&motion->radius, radius);
        M_Select(&motion->radius_step, radius_step);
        if (M_Present(tilt)) {
            motion->tilt = Angle_Normalize(tilt);
        }
        M_Select(&motion->ellipse_ratio, ratio);
        motion->flags |= ENEMY_MOTION_ORBIT;
        if (elliptical) {
            motion->flags |= ENEMY_MOTION_ELLIPSE;
        }
        Enemy_PlaceMotion(motion);
        Enemy_UpdatePosition(enemy);
        break;
    }
    case ECL_OP_MOVE_ORBIT_TIME_ABS:
    case ECL_OP_MOVE_ORBIT_TIME_REL: {
        const float speed = M_Real(enemy, instr, 2);
        const float radius = M_Real(enemy, instr, 3);
        const float radius_step = M_Real(enemy, instr, 4);
        const VEC2 angular_goal = {
            0.0f,
            M_Present(speed) ? speed : motion->speed,
        };
        const VEC2 radial_goal = {
            M_Present(radius) ? radius : motion->radius,
            M_Present(radius_step) ? radius_step : motion->radius_step,
        };
        const int32_t frames = M_Integer(enemy, instr, 0);
        const int32_t mode = M_Integer(enemy, instr, 1);
        M_StartPair(
            heading, (VEC2) { motion->angle, motion->speed }, angular_goal,
            frames, mode);
        M_StartPair(
            radial, (VEC2) { motion->radius, motion->radius_step }, radial_goal,
            frames, mode);
        motion->flags |= ENEMY_MOTION_ORBIT;
        Enemy_PlaceMotion(motion);
        Enemy_UpdatePosition(enemy);
        break;
    }
    case ECL_OP_MOVE_ELLIPSE_TIME_ABS:
    case ECL_OP_MOVE_ELLIPSE_TIME_REL: {
        const float angle = M_Real(enemy, instr, 2);
        const float speed = M_Real(enemy, instr, 3);
        const float radius = M_Real(enemy, instr, 4);
        const float radius_step = M_Real(enemy, instr, 5);
        const float tilt = M_Real(enemy, instr, 6);
        const float ratio = M_Real(enemy, instr, 7);
        const VEC2 angular_goal = {
            M_Present(angle) ? angle : motion->angle,
            M_Present(speed) ? speed : motion->speed,
        };
        const VEC2 radial_goal = {
            M_Present(radius) ? radius : motion->radius,
            M_Present(radius_step) ? radius_step : motion->radius_step,
        };
        const VEC2 ellipse_goal = {
            M_Present(tilt) ? tilt : motion->tilt,
            M_Present(ratio) ? ratio : motion->ellipse_ratio,
        };
        const int32_t frames = M_Integer(enemy, instr, 0);
        const int32_t mode = M_Integer(enemy, instr, 1);
        M_StartPair(
            heading, (VEC2) { motion->angle, motion->speed }, angular_goal,
            frames, mode);
        M_StartPair(
            radial, (VEC2) { motion->radius, motion->radius_step }, radial_goal,
            frames, mode);
        M_StartPair(
            ellipse, (VEC2) { motion->tilt, motion->ellipse_ratio },
            ellipse_goal, frames, mode);
        motion->velocity = motion->pos;
        motion->flags |= ENEMY_MOTION_ORBIT | ENEMY_MOTION_ELLIPSE;
        Enemy_PlaceMotion(motion);
        Enemy_UpdatePosition(enemy);
        break;
    }
    case ECL_OP_MOVE_RANDOM_ABS:
    case ECL_OP_MOVE_RANDOM_REL: {
        float angle;
        if (enemy->final.pos.x
            < enemy->limit_center.x - enemy->limit_size.x * 0.25) {
            angle = (float)(M_RandomAngle() / 3.0);
        } else if (
            enemy->final.pos.x
            > enemy->limit_center.x + enemy->limit_size.x * 0.25) {
            angle = Angle_Normalize((float)(M_RandomAngle() / 3.0 + MATH_PI));
        } else if (enemy->final.pos.x < g_Player->movement.pos.x) {
            angle = (float)(M_RandomAngle() * 0.5);
        } else {
            angle = Angle_Normalize((float)(M_RandomAngle() * 0.5 + MATH_PI));
        }
        if (enemy->final.pos.y
            < enemy->limit_center.y - enemy->limit_size.y * 0.25) {
            angle = Math_Abs(angle);
        } else if (
            enemy->final.pos.y
            > enemy->limit_center.y + enemy->limit_size.y * 0.25) {
            angle = -Math_Abs(angle);
        }
        const int32_t mode = M_Integer(enemy, instr, 1);
        const float speed = M_Real(enemy, instr, 2);
        const int32_t frames = M_Integer(enemy, instr, 0);
        M_StartPair(
            heading, (VEC2) { angle, speed }, (VEC2) { angle, 0.0f }, frames,
            mode);
        motion->flags &= ~(uint32_t)ENEMY_MOTION_ORBIT;
        break;
    }
    case ECL_OP_MOVE_TO_BOSS_ABS:
    case ECL_OP_MOVE_TO_BOSS_REL:
        ASSERT(enemy->pool->bosses[0] != nullptr);
        motion->pos = enemy->pool->bosses[0]->final.pos;
        break;
    case ECL_OP_RESET_MOTION:
        enemy->abs.pos = Vec3_Add(enemy->rel.pos, enemy->abs.pos);
        memset(&enemy->rel.pos, 0, sizeof(enemy->rel.pos));
        memset(&enemy->abs.velocity, 0, sizeof(enemy->abs.velocity));
        memset(&enemy->rel.velocity, 0, sizeof(enemy->rel.velocity));
        enemy->abs.speed = 0.0f;
        enemy->rel.speed = 0.0f;
        enemy->abs.flags &=
            ~(uint32_t)(ENEMY_MOTION_ORBIT | ENEMY_MOTION_ELLIPSE);
        enemy->rel.flags &=
            ~(uint32_t)(ENEMY_MOTION_ORBIT | ENEMY_MOTION_ELLIPSE);
        enemy->abs_path.end_time = 0;
        enemy->rel_path.end_time = 0;
        for (int32_t i = 0; i < ENEMY_PAIR_COUNT; i++) {
            enemy->pairs[i].end_time = 0;
        }
        break;
    case ECL_OP_SET_BOUNDS:
        enemy->flags |= ENEMY_FLAG_LIMITED;
        enemy->limit_center.x = M_Real(enemy, instr, 0);
        enemy->limit_center.y = M_Real(enemy, instr, 1);
        enemy->limit_size.x = M_Real(enemy, instr, 2);
        enemy->limit_size.y = M_Real(enemy, instr, 3);
        break;
    case ECL_OP_CLEAR_BOUNDS:
        enemy->flags &= ~(uint32_t)ENEMY_FLAG_LIMITED;
        break;
    }
    return ECL_STEP_NEXT;
}
