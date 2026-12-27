#include "th095/enemy/ecl/vars.h"

#include "th095/enemy/pool.h"
#include "th095/player.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

static ECL_CALL_ARGS m_CallArgs;

static bool M_InRange(const int32_t value, const int32_t first, int32_t count)
{
    return value >= first && value < first + count;
}

static VEC3 M_TargetPos(void)
{
    const ENEMY *const target = g_EnemyPool->photo_targets[0];
    return target != nullptr ? target->world_pos : (VEC3) { 0 };
}

// Returns the float that value names, and sets *found when it names one.
static float M_GetFloat(ENEMY *const enemy, const int32_t value, bool *found)
{
    const ECL_VARS *const vars = &enemy->script.state->vars;
    *found = true;
    if (M_InRange(value, ECL_VAR_INT_0, ECL_LOCAL_VAR_COUNT)) {
        return (float)vars->ints[value - ECL_VAR_INT_0];
    }
    if (M_InRange(value, ECL_VAR_FLOAT_0, ECL_LOCAL_VAR_COUNT)) {
        return vars->floats[value - ECL_VAR_FLOAT_0];
    }
    if (M_InRange(value, ECL_VAR_EXTRA_INT_0, ECL_EXTRA_VAR_COUNT)) {
        return (float)vars->extra_ints[value - ECL_VAR_EXTRA_INT_0];
    }
    if (M_InRange(value, ECL_VAR_EXTRA_FLOAT_0, ECL_EXTRA_VAR_COUNT)) {
        return vars->extra_floats[value - ECL_VAR_EXTRA_FLOAT_0];
    }
    if (M_InRange(value, ECL_VAR_ARG_INT_0, ECL_CALL_ARG_COUNT)) {
        return (float)vars->args.ints[value - ECL_VAR_ARG_INT_0];
    }
    if (M_InRange(value, ECL_VAR_ARG_FLOAT_0, ECL_CALL_ARG_COUNT)) {
        return vars->args.floats[value - ECL_VAR_ARG_FLOAT_0];
    }
    if (M_InRange(value, ECL_VAR_CALL_INT_0, ECL_CALL_ARG_COUNT)) {
        return (float)m_CallArgs.ints[value - ECL_VAR_CALL_INT_0];
    }
    if (M_InRange(value, ECL_VAR_CALL_FLOAT_0, ECL_CALL_ARG_COUNT)) {
        return m_CallArgs.floats[value - ECL_VAR_CALL_FLOAT_0];
    }
    if (M_InRange(value, ECL_VAR_SCHEDULE_PHOTO_0, ECL_SCHEDULE_VAR_COUNT)) {
        return (float)
            enemy->script.schedule_photos[value - ECL_VAR_SCHEDULE_PHOTO_0];
    }
    switch ((ECL_VAR)value) {
    case ECL_VAR_RANDOM_U31:
        return (float)(Random_U32() & 0x7fffffff);
    case ECL_VAR_RANDOM_F32:
        return Random_F32();
    case ECL_VAR_RANDOM_I32:
        return (float)(int32_t)Random_U32();
    case ECL_VAR_RANDOM_F32_SIGNED:
        return Random_F32Signed();
    case ECL_VAR_RANDOM_ANGLE:
        return Random_F32() * MATH_TWO_PI - MATH_PI;
    case ECL_VAR_POS_X:
        return enemy->world_pos.x;
    case ECL_VAR_POS_Y:
        return enemy->world_pos.y;
    case ECL_VAR_POS_Z:
        return enemy->world_pos.z;
    case ECL_VAR_PLAYER_X:
        return g_Player->pos.x;
    case ECL_VAR_PLAYER_Y:
        return g_Player->pos.y;
    case ECL_VAR_PLAYER_Z:
        return g_Player->pos.z;
    case ECL_VAR_ANGLE_TO_PLAYER:
        return EnemyEcl_AngleToPlayer(enemy->world_pos);
    case ECL_VAR_SHOT_ANGLE_TO_PLAYER:
        return EnemyEcl_AngleToPlayer(
            Vec3_Add(enemy->world_pos, enemy->shot_offset));
    case ECL_VAR_TIMER:
        return (float)enemy->timer.current;
    case ECL_VAR_DISTANCE_TO_PLAYER:
        return Vec3_Length(Vec3_Sub(g_Player->pos, enemy->world_pos));
    case ECL_VAR_LIFE:
        return (float)enemy->life;
    case ECL_VAR_ANGLE:
        return enemy->angle;
    case ECL_VAR_ANGULAR_VELOCITY:
        return enemy->angular_velocity;
    case ECL_VAR_SPEED:
        return enemy->speed;
    case ECL_VAR_ACCELERATION:
        return enemy->acceleration;
    case ECL_VAR_ORBIT_RADIUS:
        return enemy->orbit_radius;
    case ECL_VAR_MOVE_ORIGIN_X:
        return enemy->move_origin.x;
    case ECL_VAR_MOVE_ORIGIN_Y:
        return enemy->move_origin.y;
    case ECL_VAR_MOVE_ORIGIN_Z:
        return enemy->move_origin.z;
    case ECL_VAR_ORBIT_ANGLE:
        return enemy->orbit_angle;
    case ECL_VAR_ORBIT_ANGULAR_VELOCITY:
        return enemy->orbit_angular_velocity;
    case ECL_VAR_MOVE_DELTA_X:
        return enemy->move_delta.x;
    case ECL_VAR_MOVE_DELTA_Y:
        return enemy->move_delta.y;
    case ECL_VAR_MOVE_DELTA_Z:
        return enemy->move_delta.z;
    case ECL_VAR_ZERO:
        return 0.0f;
    case ECL_VAR_PHOTO_SLOT:
        return (float)enemy->photo_slot;
    case ECL_VAR_POS_DELTA_X:
        return enemy->pos_delta.x;
    case ECL_VAR_POS_DELTA_Y:
        return enemy->pos_delta.y;
    case ECL_VAR_POS_DELTA_Z:
        return enemy->pos_delta.z;
    case ECL_VAR_ITEM:
        return (float)enemy->item;
    case ECL_VAR_SCORE:
        return (float)enemy->score;
    case ECL_VAR_PHOTOS:
        return (float)g_PlayerCamera->photos;
    case ECL_VAR_PHOTOS_TAKEN:
        return (float)g_PlayerCamera->photos_taken;
    case ECL_VAR_TARGET_X:
        return M_TargetPos().x;
    case ECL_VAR_TARGET_Y:
        return M_TargetPos().y;
    default:
        *found = false;
        return 0.0f;
    }
}

int32_t EnemyEcl_GetIntOperand(ENEMY *const enemy, const int32_t value)
{
    const ECL_VARS *const vars = &enemy->script.state->vars;
    if (M_InRange(value, ECL_VAR_INT_0, ECL_LOCAL_VAR_COUNT)) {
        return vars->ints[value - ECL_VAR_INT_0];
    }
    if (M_InRange(value, ECL_VAR_EXTRA_INT_0, ECL_EXTRA_VAR_COUNT)) {
        return vars->extra_ints[value - ECL_VAR_EXTRA_INT_0];
    }
    if (M_InRange(value, ECL_VAR_ARG_INT_0, ECL_CALL_ARG_COUNT)) {
        return vars->args.ints[value - ECL_VAR_ARG_INT_0];
    }
    if (M_InRange(value, ECL_VAR_CALL_INT_0, ECL_CALL_ARG_COUNT)) {
        return m_CallArgs.ints[value - ECL_VAR_CALL_INT_0];
    }
    if (M_InRange(value, ECL_VAR_SCHEDULE_PHOTO_0, ECL_SCHEDULE_VAR_COUNT)) {
        return enemy->script.schedule_photos[value - ECL_VAR_SCHEDULE_PHOTO_0];
    }
    switch ((ECL_VAR)value) {
    case ECL_VAR_RANDOM_U31:
        return (int32_t)(Random_U32() & 0x7fffffff);
    case ECL_VAR_RANDOM_I32:
        return (int32_t)Random_U32();
    case ECL_VAR_TIMER:
        return enemy->timer.current;
    case ECL_VAR_LIFE:
        return enemy->life;
    case ECL_VAR_ZERO:
        return 0;
    case ECL_VAR_PHOTO_SLOT:
        return enemy->photo_slot;
    case ECL_VAR_ITEM:
        return enemy->item;
    case ECL_VAR_SCORE:
        return enemy->score;
    case ECL_VAR_PHOTOS:
        return g_PlayerCamera->photos;
    case ECL_VAR_PHOTOS_TAKEN:
        return g_PlayerCamera->photos_taken;
    case ECL_VAR_RANDOM_ANGLE:
    case ECL_VAR_SHOT_ANGLE_TO_PLAYER:
        return value;
    default:
        break;
    }
    bool found;
    const float f = M_GetFloat(enemy, value, &found);
    return found ? (int32_t)f : value;
}

float EnemyEcl_GetFloatOperand(ENEMY *const enemy, const float value)
{
    bool found;
    const float f = M_GetFloat(enemy, (int32_t)value, &found);
    return found ? f : value;
}

int32_t EnemyEcl_GetIntArg(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    const int32_t word = instr->args[n].i;
    if ((instr->param_mask & (1u << n)) == 0) {
        return word;
    }
    return EnemyEcl_GetIntOperand(enemy, word);
}

float EnemyEcl_GetFloatArg(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    const float word = instr->args[n].f;
    if ((instr->param_mask & (1u << n)) == 0) {
        return word;
    }
    return EnemyEcl_GetFloatOperand(enemy, word);
}

int32_t *EnemyEcl_GetIntVar(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n)
{
    int32_t *const word = &instr->args[n].i;
    if ((instr->param_mask & (1u << n)) == 0) {
        return word;
    }
    ECL_VARS *const vars = &enemy->script.state->vars;
    const int32_t value = *word;
    if (M_InRange(value, ECL_VAR_INT_0, ECL_LOCAL_VAR_COUNT)) {
        return &vars->ints[value - ECL_VAR_INT_0];
    }
    if (M_InRange(value, ECL_VAR_EXTRA_INT_0, ECL_EXTRA_VAR_COUNT)) {
        return &vars->extra_ints[value - ECL_VAR_EXTRA_INT_0];
    }
    if (M_InRange(value, ECL_VAR_ARG_INT_0, ECL_CALL_ARG_COUNT)) {
        return &vars->args.ints[value - ECL_VAR_ARG_INT_0];
    }
    if (M_InRange(value, ECL_VAR_CALL_INT_0, ECL_CALL_ARG_COUNT)) {
        return &m_CallArgs.ints[value - ECL_VAR_CALL_INT_0];
    }
    switch ((ECL_VAR)value) {
    case ECL_VAR_TIMER:
        return &enemy->timer.current;
    case ECL_VAR_LIFE:
        return &enemy->life;
    case ECL_VAR_ITEM:
        return &enemy->item;
    case ECL_VAR_SCORE:
        return &enemy->score;
    default:
        return word;
    }
}

float *EnemyEcl_GetFloatVarOf(ENEMY *const enemy, float *const word)
{
    ECL_VARS *const vars = &enemy->script.state->vars;
    const int32_t value = (int32_t)*word;
    if (M_InRange(value, ECL_VAR_FLOAT_0, ECL_LOCAL_VAR_COUNT)) {
        return &vars->floats[value - ECL_VAR_FLOAT_0];
    }
    if (M_InRange(value, ECL_VAR_EXTRA_FLOAT_0, ECL_EXTRA_VAR_COUNT)) {
        return &vars->extra_floats[value - ECL_VAR_EXTRA_FLOAT_0];
    }
    if (M_InRange(value, ECL_VAR_ARG_FLOAT_0, ECL_CALL_ARG_COUNT)) {
        return &vars->args.floats[value - ECL_VAR_ARG_FLOAT_0];
    }
    if (M_InRange(value, ECL_VAR_CALL_FLOAT_0, ECL_CALL_ARG_COUNT)) {
        return &m_CallArgs.floats[value - ECL_VAR_CALL_FLOAT_0];
    }
    switch ((ECL_VAR)value) {
    case ECL_VAR_POS_X:
        return &enemy->pos.x;
    case ECL_VAR_POS_Y:
        return &enemy->pos.y;
    case ECL_VAR_POS_Z:
        return &enemy->pos.z;
    case ECL_VAR_MOVE_ORIGIN_X:
        return &enemy->move_origin.x;
    case ECL_VAR_MOVE_ORIGIN_Y:
        return &enemy->move_origin.y;
    case ECL_VAR_MOVE_ORIGIN_Z:
        return &enemy->move_origin.z;
    case ECL_VAR_MOVE_DELTA_X:
        return &enemy->move_delta.x;
    case ECL_VAR_MOVE_DELTA_Y:
        return &enemy->move_delta.y;
    case ECL_VAR_MOVE_DELTA_Z:
        return &enemy->move_delta.z;
    case ECL_VAR_ANGLE:
        return &enemy->angle;
    case ECL_VAR_ANGULAR_VELOCITY:
        return &enemy->angular_velocity;
    case ECL_VAR_SPEED:
        return &enemy->speed;
    case ECL_VAR_ACCELERATION:
        return &enemy->acceleration;
    case ECL_VAR_ORBIT_RADIUS:
        return &enemy->orbit_radius;
    case ECL_VAR_ORBIT_ANGLE:
        return &enemy->orbit_angle;
    case ECL_VAR_ORBIT_ANGULAR_VELOCITY:
        return &enemy->orbit_angular_velocity;
    default:
        return word;
    }
}

float *EnemyEcl_GetFloatVar(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n)
{
    float *const word = &instr->args[n].f;
    if ((instr->param_mask & (1u << n)) == 0) {
        return word;
    }
    return EnemyEcl_GetFloatVarOf(enemy, word);
}

float EnemyEcl_AngleToPlayer(const VEC3 pos)
{
    const float dx = g_Player->pos.x - pos.x;
    const float dy = g_Player->pos.y - pos.y;
    if (dy == 0.0f && dx == 0.0f) {
        return MATH_HALF_PI;
    }
    return X87_Atan2(dy, dx);
}

const ECL_CALL_ARGS *EnemyEcl_GetCallArgs(void)
{
    return &m_CallArgs;
}

void EnemyEcl_ResetCallArgs(void)
{
    memset(&m_CallArgs, 0, sizeof(m_CallArgs));
}

static int32_t M_ArithInt(const int16_t op, const int32_t a, const int32_t b)
{
    switch (op) {
    case 0:
        return (int32_t)((uint32_t)a + (uint32_t)b);
    case 1:
        return (int32_t)((uint32_t)a - (uint32_t)b);
    case 2:
        return (int32_t)((uint32_t)a * (uint32_t)b);
    case 3:
        return b != 0 ? a / b : a;
    default:
        return b != 0 ? a % b : a;
    }
}

static float M_ArithFloat(const int16_t op, const float a, const float b)
{
    switch (op) {
    case 0:
        return a + b;
    case 1:
        return a - b;
    case 2:
        return a * b;
    case 3:
        return a / b;
    default:
        return fmodf(a, b);
    }
}

ECL_STEP EnemyEcl_SetInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    *EnemyEcl_GetIntVar(enemy, instr, 0) = EnemyEcl_GetIntArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    *EnemyEcl_GetFloatVar(enemy, instr, 0) =
        EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomSignInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t sign = (Random_U16() & 1) != 0 ? 1 : -1;
    *EnemyEcl_GetIntVar(enemy, instr, 0) =
        sign * EnemyEcl_GetIntArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomSignFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float sign = (Random_U16() & 1) != 0 ? 1.0f : -1.0f;
    *EnemyEcl_GetFloatVar(enemy, instr, 0) =
        sign * EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ArithAssignInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    int32_t *const var = EnemyEcl_GetIntVar(enemy, instr, 0);
    const int32_t b = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int16_t op = (int16_t)(instr->opcode - ECL_OP_ADD_ASSIGN_INT);
    *var = M_ArithInt(op, *var, b);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ArithAssignFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    float *const var = EnemyEcl_GetFloatVar(enemy, instr, 0);
    const int16_t op = (int16_t)(instr->opcode - ECL_OP_ADD_ASSIGN_FLOAT);
    const float b = EnemyEcl_GetFloatArg(enemy, instr, 1);
    // The remainder reads word 0 through its variable, as the others
    // read the variable itself.
    const float a = op == 4 ? EnemyEcl_GetFloatArg(enemy, instr, 0) : *var;
    *var = M_ArithFloat(op, a, b);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ArithInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t a = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t b = EnemyEcl_GetIntArg(enemy, instr, 2);
    const int16_t op = (int16_t)(instr->opcode - ECL_OP_ADD_INT);
    *EnemyEcl_GetIntVar(enemy, instr, 0) = M_ArithInt(op, a, b);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ArithFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float a = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float b = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const int16_t op = (int16_t)(instr->opcode - ECL_OP_ADD_FLOAT);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = M_ArithFloat(op, a, b);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Increment(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t step = instr->opcode == ECL_OP_INCREMENT ? 1 : -1;
    int32_t *const var = EnemyEcl_GetIntVar(enemy, instr, 0);
    *var = M_ArithInt(0, *var, step);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Sin(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    *EnemyEcl_GetFloatVar(enemy, instr, 0) =
        X87_Sin(EnemyEcl_GetFloatArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Cos(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    *EnemyEcl_GetFloatVar(enemy, instr, 0) =
        X87_Cos(EnemyEcl_GetFloatArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Angle(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float dx = EnemyEcl_GetFloatArg(enemy, instr, 3)
        - EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float dy = EnemyEcl_GetFloatArg(enemy, instr, 4)
        - EnemyEcl_GetFloatArg(enemy, instr, 2);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = X87_Atan2(dy, dx);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_NormalizeAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float angle = EnemyEcl_GetFloatArg(enemy, instr, 0);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = Angle_AddNormalize(angle, 0.0f);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PolarNormalized(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float angle =
        Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 2), 0.0f);
    const float length = EnemyEcl_GetFloatArg(enemy, instr, 3);
    float x;
    float y;
    X87_SinCosScale(angle, length, &x, &y);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = x;
    *EnemyEcl_GetFloatVar(enemy, instr, 1) = y;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Polar(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    // Reads the angle and length again for x, after y is written.
    float x;
    float y;
    X87_SinCosScale(
        EnemyEcl_GetFloatArg(enemy, instr, 2),
        EnemyEcl_GetFloatArg(enemy, instr, 3), &x, &y);
    *EnemyEcl_GetFloatVar(enemy, instr, 1) = y;
    X87_SinCosScale(
        EnemyEcl_GetFloatArg(enemy, instr, 2),
        EnemyEcl_GetFloatArg(enemy, instr, 3), &x, &y);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = x;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Distance(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float dx = EnemyEcl_GetFloatArg(enemy, instr, 1)
        - EnemyEcl_GetFloatArg(enemy, instr, 3);
    const float dy = EnemyEcl_GetFloatArg(enemy, instr, 2)
        - EnemyEcl_GetFloatArg(enemy, instr, 4);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = sqrtf(dx * dx + dy * dy);
    return ECL_STEP_NEXT;
}
