#include "th07/enemy/ecl/vars.h"

#include "th07/enemy/manager.h"
#include "th07/game_time.h"
#include "th07/player.h"
#include "th07/session.h"

#include "core/base/assert.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

#include <string.h>

#define M_INTERP_HERMITE 7
#define M_HALF_PI 1.5707964f
#define M_QUARTER_PI 0.7853982f
#define M_THREE_QUARTER_PI 2.3561945f
#define M_PI_F 3.1415927f
#define M_TWO_PI 6.2831855f

// Hold the shared variables 10037 to 10044. They last across loads.
static int32_t m_SharedInts[4];
static float m_SharedFloats[4];

// Hold the values that variables 10016 and 10017 point at. A write to
// either goes on to the session.
static int32_t m_Difficulty;
static int32_t m_Rank;

// Holds a copy of the player position for variables 10021 to 10023. A
// store to them changes the copy only.
static VEC3 m_PlayerPos;

static float M_Length(const VEC3 v)
{
    return X87_Sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

static ECL_VARS *M_Vars(ENEMY *const enemy)
{
    return &enemy->script.state.vars;
}

// Returns the value of operand id: a variable, truncated when it holds a
// float, or another value from 10000 on; any other id is its own value.
static int32_t M_GetInt(ENEMY *const enemy, const int32_t id)
{
    const ECL_VARS *const vars = M_Vars(enemy);
    if (id >= 10000 && id <= 10003) {
        return vars->ints[id - 10000];
    }
    if (id >= 10012 && id <= 10015) {
        return vars->ints[4 + id - 10012];
    }
    if (id >= 10029 && id <= 10032) {
        return vars->ints[8 + id - 10029];
    }
    if (id >= 10004 && id <= 10011) {
        return X87_Ftol(vars->floats[id - 10004]);
    }
    if (id >= 10033 && id <= 10036) {
        return X87_Ftol(vars->floats[10 + id - 10033]);
    }
    if (id >= 10037 && id <= 10040) {
        return m_SharedInts[id - 10037];
    }
    if (id >= 10041 && id <= 10044) {
        return X87_Ftol(m_SharedFloats[id - 10041]);
    }
    if (id >= 10066 && id <= 10069) {
        return enemy->callbacks.life[id - 10066];
    }
    switch (id) {
    case 10016:
        return g_Session->run.difficulty;
    case 10017:
        return g_Session->rank.value;
    case 10025:
        return enemy->callbacks.timer.current;
    case 10027:
        return enemy->life;
    case 10028:
        return g_Session->run.shot_index;
    case 10072:
    case 10073:
        return X87_Ftol(vars->floats[8 + id - 10072]);
    case 10018:
        return X87_Ftol(enemy->move.pos.x);
    case 10019:
        return X87_Ftol(enemy->move.pos.y);
    case 10020:
        return X87_Ftol(enemy->move.pos.z);
    case 10021:
        return X87_Ftol(g_Player->pos.x);
    case 10022:
        return X87_Ftol(g_Player->pos.y);
    case 10023:
        return X87_Ftol(g_Player->pos.z);
    case 10050:
        return X87_Ftol(enemy->move.start.x);
    case 10051:
        return X87_Ftol(enemy->move.start.y);
    case 10052:
        return X87_Ftol(enemy->move.start.z);
    case 10063:
        return X87_Ftol(enemy->move.step.x);
    case 10064:
        return X87_Ftol(enemy->move.step.y);
    case 10065:
        return X87_Ftol(enemy->move.step.z);
    case 10045:
        return X87_Ftol(enemy->move.angle);
    case 10046:
        return X87_Ftol(enemy->move.angular_velocity);
    case 10047:
        return X87_Ftol(enemy->move.speed);
    case 10048:
        return X87_Ftol(enemy->move.acceleration);
    case 10049:
        return X87_Ftol(enemy->move.circle.radius);
    case 10053:
        return X87_Ftol(enemy->move.circle.angle);
    case 10054:
        return X87_Ftol(enemy->move.circle.angular_velocity);
    case 10055:
        return (int32_t)Random_U32();
    case 10056:
        return EnemyEcl_WrapInt(
            (int64_t)Random_U32InRange((uint32_t)vars->ints[8])
            + vars->ints[9]);
    case 10061:
        return enemy->last_damage;
    case 10062:
        return enemy->boss_index;
    case 10070:
        return enemy->death.item;
    case 10071:
        return enemy->score;
    case 10024:
        return X87_Ftol(Player_GetAngleFrom(enemy->move.pos));
    case 10026:
        return X87_Ftol(M_Length(Vec3_Sub(g_Player->pos, enemy->move.pos)));
    default:
        return id;
    }
}

// Returns the int variable that operand names, or operand itself when it
// names none or when bit is not negative and clear in mask. This table
// names fewer variables than M_GetInt reads.
static int32_t *M_ResolveInt(
    ENEMY *const enemy, int32_t *const operand, const uint16_t mask,
    const int32_t bit)
{
    if (bit >= 0 && (mask & (1u << bit)) == 0) {
        return operand;
    }
    ECL_VARS *const vars = M_Vars(enemy);
    const int32_t id = *operand;
    if (id >= 10000 && id <= 10003) {
        return &vars->ints[id - 10000];
    }
    if (id >= 10029 && id <= 10032) {
        return &vars->ints[8 + id - 10029];
    }
    if (id >= 10012 && id <= 10015) {
        return &vars->ints[4 + id - 10012];
    }
    if (id >= 10037 && id <= 10040) {
        return &m_SharedInts[id - 10037];
    }
    if (id == 10016) {
        m_Difficulty = g_Session->run.difficulty;
        return &m_Difficulty;
    }
    if (id == 10017) {
        m_Rank = g_Session->rank.value;
        return &m_Rank;
    }
    if (id == 10025) {
        return &enemy->callbacks.timer.current;
    }
    if (id == 10027) {
        return &enemy->life;
    }
    if (id == 10070) {
        return &enemy->death.item;
    }
    if (id == 10071) {
        return &enemy->score;
    }
    return operand;
}

// Returns the value of float operand id as M_GetInt does, with its own
// list of ids; 10055, 10056 and 10060 draw random floats.
static float M_GetFloat(ENEMY *const enemy, const float id)
{
    const ECL_VARS *const vars = M_Vars(enemy);
    const int32_t n = X87_Ftol(id);
    if (n >= 10000 && n <= 10003) {
        return (float)vars->ints[n - 10000];
    }
    if (n >= 10029 && n <= 10032) {
        return (float)vars->ints[8 + n - 10029];
    }
    if (n >= 10012 && n <= 10015) {
        return (float)vars->ints[4 + n - 10012];
    }
    if (n >= 10037 && n <= 10040) {
        return (float)m_SharedInts[n - 10037];
    }
    if (n >= 10041 && n <= 10044) {
        return m_SharedFloats[n - 10041];
    }
    if (n >= 10004 && n <= 10011) {
        return vars->floats[n - 10004];
    }
    if (n >= 10033 && n <= 10036) {
        return vars->floats[10 + n - 10033];
    }
    if (n >= 10066 && n <= 10069) {
        return (float)enemy->callbacks.life[n - 10066];
    }
    switch (n) {
    case 10016:
        return (float)g_Session->run.difficulty;
    case 10017:
        return (float)g_Session->rank.value;
    case 10025:
        return (float)enemy->callbacks.timer.current;
    case 10027:
        return (float)enemy->life;
    case 10028:
        return (float)g_Session->run.shot_index;
    case 10070:
        return (float)enemy->death.item;
    case 10071:
        return (float)enemy->score;
    case 10018:
        return enemy->move.pos.x;
    case 10019:
        return enemy->move.pos.y;
    case 10020:
        return enemy->move.pos.z;
    case 10021:
        return g_Player->pos.x;
    case 10022:
        return g_Player->pos.y;
    case 10023:
        return g_Player->pos.z;
    case 10072:
    case 10073:
        return vars->floats[8 + n - 10072];
    case 10050:
        return enemy->move.start.x;
    case 10051:
        return enemy->move.start.y;
    case 10052:
        return enemy->move.start.z;
    case 10057:
        return enemy->move.delta.x;
    case 10058:
        return enemy->move.delta.y;
    case 10059:
        return enemy->move.delta.z;
    case 10063:
        return enemy->move.step.x;
    case 10064:
        return enemy->move.step.y;
    case 10065:
        return enemy->move.step.z;
    case 10024:
        return Player_GetAngleFrom(enemy->move.pos);
    case 10045:
        return enemy->move.angle;
    case 10046:
        return enemy->move.angular_velocity;
    case 10047:
        return enemy->move.speed;
    case 10048:
        return enemy->move.acceleration;
    case 10049:
        return enemy->move.circle.radius;
    case 10053:
        return enemy->move.circle.angle;
    case 10054:
        return enemy->move.circle.angular_velocity;
    case 10055:
        return Random_F32();
    case 10056:
        return Random_F32InRange(vars->floats[10]) + vars->floats[11];
    case 10060:
        return Random_F32() * M_TWO_PI - M_PI_F;
    case 10062:
        return (float)enemy->boss_index;
    case 10061:
        return (float)enemy->last_damage;
    case 10026:
        return M_Length(Vec3_Sub(g_Player->pos, enemy->move.pos));
    default:
        return id;
    }
}

// Returns the float variable that operand names, as M_ResolveInt does.
static float *M_ResolveFloat(
    ENEMY *const enemy, float *const operand, const uint16_t mask,
    const int32_t bit)
{
    if (bit >= 0 && (mask & (1u << bit)) == 0) {
        return operand;
    }
    ECL_VARS *const vars = M_Vars(enemy);
    const int32_t n = X87_Ftol(*operand);
    if (n >= 10004 && n <= 10011) {
        return &vars->floats[n - 10004];
    }
    if (n >= 10033 && n <= 10036) {
        return &vars->floats[10 + n - 10033];
    }
    if (n >= 10041 && n <= 10044) {
        return &m_SharedFloats[n - 10041];
    }
    switch (n) {
    case 10018:
        return &enemy->move.pos.x;
    case 10019:
        return &enemy->move.pos.y;
    case 10020:
        return &enemy->move.pos.z;
    case 10021:
        m_PlayerPos = g_Player->pos;
        return &m_PlayerPos.x;
    case 10022:
        m_PlayerPos = g_Player->pos;
        return &m_PlayerPos.y;
    case 10023:
        m_PlayerPos = g_Player->pos;
        return &m_PlayerPos.z;
    case 10072:
    case 10073:
        return &vars->floats[8 + n - 10072];
    case 10050:
        return &enemy->move.start.x;
    case 10051:
        return &enemy->move.start.y;
    case 10052:
        return &enemy->move.start.z;
    case 10057:
        return &enemy->move.delta.x;
    case 10058:
        return &enemy->move.delta.y;
    case 10059:
        return &enemy->move.delta.z;
    case 10045:
        return &enemy->move.angle;
    case 10046:
        return &enemy->move.angular_velocity;
    case 10047:
        return &enemy->move.speed;
    case 10048:
        return &enemy->move.acceleration;
    case 10049:
        return &enemy->move.circle.radius;
    case 10053:
        return &enemy->move.circle.angle;
    case 10054:
        return &enemy->move.circle.angular_velocity;
    default:
        return operand;
    }
}

static bool M_IsVar(const ECL_INSTR *const instr, const uint16_t bit)
{
    return (instr->param_mask & bit) != 0;
}

static float *M_GetFloatVar(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n)
{
    return M_ResolveFloat(enemy, &instr->args[n].f, instr->param_mask, n);
}

static void M_SetFloatArg(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n,
    const float value)
{
    *M_GetFloatVar(enemy, instr, n) = value;
}

// Returns a random angle turned away from the edges of the bounds that
// enemy is near.
static float M_PickAngleInBounds(const ENEMY *const enemy)
{
    float angle;
    if (g_Player->pos.x < enemy->move.pos.x) {
        angle = Angle_AddNormalize(
            Random_F32InRange(M_HALF_PI) + M_THREE_QUARTER_PI, 0.0f);
    } else {
        angle = Random_F32InRange(M_HALF_PI) - M_QUARTER_PI;
    }
    if (enemy->move.bounds_min.x + 96.0f > enemy->move.pos.x) {
        if (angle > M_HALF_PI) {
            angle = M_PI_F - angle;
        } else if (angle < -M_HALF_PI) {
            angle = -M_PI_F - angle;
        }
    }
    if (enemy->move.bounds_max.x - 96.0f < enemy->move.pos.x) {
        if (angle < M_HALF_PI && angle >= 0.0f) {
            // The original mirrors the angle the enemy moves at, not the
            // one drawn.
            angle = M_PI_F - enemy->move.angle;
        } else if (angle > -M_HALF_PI && angle <= 0.0f) {
            angle = -M_PI_F - angle;
        }
    }
    if (enemy->move.bounds_min.y + 48.0f > enemy->move.pos.y && angle < 0.0f) {
        angle = -angle;
    }
    if (enemy->move.bounds_max.y - 48.0f < enemy->move.pos.y && angle > 0.0f) {
        angle = -angle;
    }
    return angle;
}

// Moves the variable of interp to t along its curve. The original
// resolves the ends and the tangents as operands again each frame.
static void M_RunInterp(
    ENEMY *const enemy, ECL_INTERP *const interp, const float t)
{
    const float start = M_GetFloat(enemy, interp->from);
    const float end = M_GetFloat(enemy, interp->to);
    float value;
    if (interp->kind == M_INTERP_HERMITE) {
        const float slope_in = M_GetFloat(enemy, interp->tangent_from);
        const float slope_out = M_GetFloat(enemy, interp->tangent_to);
        const float h_start = (t - 1.0f) * (t - 1.0f) * (2.0f * t + 1.0f);
        const float h_end = t * t * (3.0f - 2.0f * t);
        const float w_in = (1.0f - t) * (1.0f - t) * t;
        const float w_out = (t - 1.0f) * t * t;
        value =
            h_start * start + h_end * end + w_in * slope_in + w_out * slope_out;
    } else {
        value = (end - start) * t + start;
    }
    *M_ResolveFloat(enemy, &interp->var, 0, -1) = value;
}

static int32_t M_Divide(const int32_t a, const int32_t b, const bool modulo)
{
    // The original faults on these.
    ASSERT(b != 0 && !(a == INT32_MIN && b == -1));
    return modulo ? a % b : a / b;
}

int32_t EnemyEcl_WrapInt(const int64_t value)
{
    return (int32_t)(uint32_t)(uint64_t)value;
}

int32_t EnemyEcl_GetIntOperand(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t value,
    const uint16_t bit)
{
    return M_IsVar(instr, bit) ? M_GetInt(enemy, value) : value;
}

float EnemyEcl_GetFloatOperand(
    ENEMY *const enemy, const ECL_INSTR *const instr, const float value,
    const uint16_t bit)
{
    return M_IsVar(instr, bit) ? M_GetFloat(enemy, value) : value;
}

int32_t EnemyEcl_GetIntArg(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetIntOperand(
        enemy, instr, instr->args[n].i, (uint16_t)(1u << n));
}

float EnemyEcl_GetFloatArg(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetFloatOperand(
        enemy, instr, instr->args[n].f, (uint16_t)(1u << n));
}

int32_t *EnemyEcl_GetIntVar(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n)
{
    return M_ResolveInt(enemy, &instr->args[n].i, instr->param_mask, n);
}

void EnemyEcl_SetIntArg(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n,
    const int32_t value)
{
    int32_t *const ref = EnemyEcl_GetIntVar(enemy, instr, n);
    *ref = value;
    if (ref == &m_Difficulty) {
        Session_SetDifficulty(m_Difficulty);
    } else if (ref == &m_Rank) {
        Session_SetRank(m_Rank);
    }
}

int16_t EnemyEcl_GetArgShort(const ECL_INSTR *const instr, const int32_t index)
{
    const uint32_t word = (uint32_t)instr->args[index / 2].i;
    return (int16_t)(uint16_t)(word >> (16 * (index % 2)));
}

uint8_t EnemyEcl_GetArgByte(const ECL_INSTR *const instr, const int32_t index)
{
    const uint32_t word = (uint32_t)instr->args[index / 4].i;
    return (uint8_t)(word >> (8 * (index % 4)));
}

int32_t EnemyEcl_LerpRank(const int32_t low, const int32_t high)
{
    return g_Session->rank.value * (high - low) / 32 + low;
}

float EnemyEcl_LerpRankFloat(const float low, const float high)
{
    return (float)g_Session->rank.value * (high - low) / 32.0f + low;
}

ENEMY *EnemyEcl_GetBoss(const int32_t index)
{
    ASSERT(index >= 0 && index < ENEMY_BOSS_COUNT);
    return g_Enemies->bosses[index];
}

ECL_STEP EnemyEcl_SetInterp(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    for (int32_t i = 0; i < ECL_INTERP_COUNT; i++) {
        ECL_INTERP *const interp = &enemy->script.state.interps[i];
        if (interp->active && interp->var != instr->args[0].f) {
            continue;
        }
        Timer_Set(&interp->timer, 0);
        interp->var = instr->args[0].f;
        interp->duration = EnemyEcl_GetIntArg(enemy, instr, 1);
        interp->kind = EnemyEcl_GetIntArg(enemy, instr, 2);
        interp->ease = EnemyEcl_GetIntArg(enemy, instr, 3);
        ASSERT(interp->kind >= 0 && interp->kind <= M_INTERP_HERMITE);
        interp->active = true;
        interp->from = EnemyEcl_GetFloatArg(enemy, instr, 4);
        interp->to = EnemyEcl_GetFloatArg(enemy, instr, 5);
        interp->tangent_from = EnemyEcl_GetFloatArg(enemy, instr, 6);
        interp->tangent_to = EnemyEcl_GetFloatArg(enemy, instr, 7);
        return ECL_STEP_NEXT;
    }
    return ECL_STEP_NEXT;
}

void EnemyEcl_RunInterps(ENEMY *const enemy)
{
    bool moved = false;
    const VEC3 saved = enemy->move.pos;
    for (int32_t i = 0; i < ECL_INTERP_COUNT; i++) {
        ECL_INTERP *const interp = &enemy->script.state.interps[i];
        if (!interp->active) {
            continue;
        }
        Timer_TickAt(&interp->timer, GameTime_GetSpeed());
        if (interp->timer.current >= interp->duration) {
            Timer_Set(&interp->timer, interp->duration);
        }
        const float t = EnemyEcl_ApplyEase(
            interp->ease,
            Timer_GetFloat(&interp->timer) / (float)interp->duration);
        M_RunInterp(enemy, interp, t);
        if (interp->timer.current >= interp->duration) {
            interp->active = false;
        }
        if (interp->var == 10018.0f || interp->var == 10019.0f
            || interp->var == 10020.0f) {
            moved = true;
        }
    }
    if (moved) {
        enemy->move.velocity.x = enemy->move.pos.x - saved.x;
        enemy->move.velocity.y = enemy->move.pos.y - saved.y;
        enemy->move.angle =
            X87_Atan2(enemy->move.velocity.y, enemy->move.velocity.x);
        enemy->move.pos = saved;
    }
}

ECL_STEP EnemyEcl_SetInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_SetIntArg(enemy, instr, 0, EnemyEcl_GetIntArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetFloatArg(enemy, instr, 0, EnemyEcl_GetFloatArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_NormalizeAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetFloatArg(
        enemy, instr, 0,
        Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 0), 0.0f));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const uint32_t range = (uint32_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    EnemyEcl_SetIntArg(enemy, instr, 0, (int32_t)Random_U32InRange(range));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomIntFrom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const uint32_t range = (uint32_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t value = (int32_t)Random_U32InRange(range);
    EnemyEcl_SetIntArg(
        enemy, instr, 0,
        EnemyEcl_WrapInt((int64_t)value + EnemyEcl_GetIntArg(enemy, instr, 2)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetFloatArg(
        enemy, instr, 0,
        Random_F32InRange(EnemyEcl_GetFloatArg(enemy, instr, 1)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomFloatFrom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float value =
        Random_F32InRange(EnemyEcl_GetFloatArg(enemy, instr, 1));
    M_SetFloatArg(
        enemy, instr, 0, value + EnemyEcl_GetFloatArg(enemy, instr, 2));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomSignInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t sign = (Random_U16() & 1) != 0 ? 1 : -1;
    EnemyEcl_SetIntArg(
        enemy, instr, 0,
        EnemyEcl_WrapInt((int64_t)sign * EnemyEcl_GetIntArg(enemy, instr, 1)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomSignFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float sign = (Random_U16() & 1) != 0 ? 1.0f : -1.0f;
    M_SetFloatArg(
        enemy, instr, 0, sign * EnemyEcl_GetFloatArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Increment(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t value = *EnemyEcl_GetIntVar(enemy, instr, 0);
    EnemyEcl_SetIntArg(
        enemy, instr, 0,
        EnemyEcl_WrapInt(
            (int64_t)value + (instr->opcode == ECL_OP_INCREMENT ? 1 : -1)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_GetBossInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    int32_t value = instr->args[1].i;
    if (M_IsVar(instr, 2)) {
        ENEMY *const boss =
            EnemyEcl_GetBoss(EnemyEcl_GetIntArg(enemy, instr, 2));
        ASSERT(boss != nullptr);
        value = M_GetInt(boss, instr->args[1].i);
    }
    EnemyEcl_SetIntArg(enemy, instr, 0, value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_GetBossFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    float value = instr->args[1].f;
    if (M_IsVar(instr, 2)) {
        ENEMY *const boss =
            EnemyEcl_GetBoss(EnemyEcl_GetIntArg(enemy, instr, 2));
        ASSERT(boss != nullptr);
        value = M_GetFloat(boss, instr->args[1].f);
    }
    M_SetFloatArg(enemy, instr, 0, value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ArithInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t a = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t b = EnemyEcl_GetIntArg(enemy, instr, 2);
    int32_t value;
    switch (instr->opcode) {
    case ECL_OP_ADD_INT:
        value = EnemyEcl_WrapInt((int64_t)a + b);
        break;
    case ECL_OP_SUB_INT:
        value = EnemyEcl_WrapInt((int64_t)a - b);
        break;
    case ECL_OP_MUL_INT:
        value = EnemyEcl_WrapInt((int64_t)a * b);
        break;
    default:
        value = M_Divide(a, b, instr->opcode == ECL_OP_MOD_INT);
        break;
    }
    EnemyEcl_SetIntArg(enemy, instr, 0, value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ArithFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float a = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float b = EnemyEcl_GetFloatArg(enemy, instr, 2);
    float value;
    switch (instr->opcode) {
    case ECL_OP_ADD_FLOAT:
        value = a + b;
        break;
    case ECL_OP_SUB_FLOAT:
        value = a - b;
        break;
    case ECL_OP_MUL_FLOAT:
        value = a * b;
        break;
    case ECL_OP_DIV_FLOAT:
        value = a / b;
        break;
    default:
        value = Math_Fmod(a, b);
        break;
    }
    M_SetFloatArg(enemy, instr, 0, value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Sin(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetFloatArg(
        enemy, instr, 0, X87_Sin(EnemyEcl_GetFloatArg(enemy, instr, 1)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Cos(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetFloatArg(
        enemy, instr, 0, X87_Cos(EnemyEcl_GetFloatArg(enemy, instr, 1)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Angle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 4)
        - EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 3)
        - EnemyEcl_GetFloatArg(enemy, instr, 1);
    M_SetFloatArg(enemy, instr, 0, X87_Atan2(y, x));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Lerp(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float scale = EnemyEcl_GetFloatArg(enemy, instr, 1)
        - EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float value = scale * EnemyEcl_GetFloatArg(enemy, instr, 3)
        + EnemyEcl_GetFloatArg(enemy, instr, 2);
    M_SetFloatArg(enemy, instr, 0, value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomFloatBetween(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float high = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float range = high - EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float value =
        Random_F32InRange(range) + EnemyEcl_GetFloatArg(enemy, instr, 1);
    M_SetFloatArg(enemy, instr, 0, value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomAngleInBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_SetFloatArg(enemy, instr, 0, M_PickAngleInBounds(enemy));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Polar(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The second pair of operands is read after the first store.
    float x;
    float y;
    float angle = EnemyEcl_GetFloatArg(enemy, instr, 2);
    X87_SinCosScale(angle, EnemyEcl_GetFloatArg(enemy, instr, 3), &x, &y);
    M_SetFloatArg(enemy, instr, 1, y);
    angle = EnemyEcl_GetFloatArg(enemy, instr, 2);
    X87_SinCosScale(angle, EnemyEcl_GetFloatArg(enemy, instr, 3), &x, &y);
    M_SetFloatArg(enemy, instr, 0, x);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomSideAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    float angle;
    if ((g_Player->pos.x < enemy->move.pos.x && enemy->move.pos.x > 96.0f)
        || enemy->move.pos.x > 288.0f) {
        angle = Angle_AddNormalize(
            Random_F32InRange(M_HALF_PI) + M_THREE_QUARTER_PI, 0.0f);
    } else {
        angle = Random_F32InRange(M_HALF_PI) - M_QUARTER_PI;
    }
    M_SetFloatArg(enemy, instr, 0, angle);
    return ECL_STEP_NEXT;
}

float EnemyEcl_ApplyEase(const int32_t ease, float t)
{
    switch (ease) {
    case ENEMY_EASE_IN:
        return t * t;
    case ENEMY_EASE_IN3:
        return t * t * t;
    case ENEMY_EASE_IN4:
        return t * t * t * t;
    case ENEMY_EASE_OUT:
        t = 1.0f - t;
        return 1.0f - t * t;
    case ENEMY_EASE_OUT3:
        t = 1.0f - t;
        return 1.0f - t * t * t;
    case ENEMY_EASE_OUT4:
        t = 1.0f - t;
        return 1.0f - t * t * t * t;
    default:
        return t;
    }
}

void EnemyEcl_CopySharedVars(ECL_VARS *const vars)
{
    memcpy(&vars->ints[8], m_SharedInts, sizeof(m_SharedInts));
    memcpy(&vars->floats[10], m_SharedFloats, sizeof(m_SharedFloats));
}
