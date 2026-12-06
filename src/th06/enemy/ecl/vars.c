#include "th06/enemy/ecl/vars.h"

#include "th06/enemy/manager.h"
#include "th06/player.h"
#include "th06/session.h"

#include "core/base/assert.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

#include <string.h>

// Tells where an operand points.
typedef enum {
    M_OPERAND_INT = 0, // a variable that holds an int
    M_OPERAND_FLOAT = 1, // a variable that holds a float
    M_OPERAND_READ_ONLY = 2,
    M_OPERAND_VALUE = 3, // the operand itself
} M_OPERAND;

// Hold the values that operands -10013, -10014, -10018 to -10021, -10023
// and -10025 point at. An increment of -10013 or -10014 goes on to the
// session.
static int32_t m_Difficulty;
static int32_t m_Rank;
static VEC3 m_PlayerPos;
static float m_PlayerAngle;
static float m_PlayerDistance;
static int32_t m_ShotTypeOperand;

static int32_t M_LoadInt(const void *const ref)
{
    int32_t value;
    memcpy(&value, ref, sizeof(value));
    return value;
}

static float M_LoadFloat(const void *const ref)
{
    float value;
    memcpy(&value, ref, sizeof(value));
    return value;
}

static void M_StoreInt(void *const ref, const int32_t value)
{
    memcpy(ref, &value, sizeof(value));
}

static void M_StoreFloat(void *const ref, const float value)
{
    memcpy(ref, &value, sizeof(value));
}

// Returns where operand points: one of the variables -10001 to -10025, or
// operand itself. Sets *type, when type is not nullptr.
static void *M_Resolve(
    ENEMY *const enemy, void *const operand, M_OPERAND *const type)
{
    ECL_STATE *const state = &enemy->script.state;
    M_OPERAND kind = M_OPERAND_VALUE;
    void *ref = operand;
    const int32_t value = M_LoadInt(operand);
    if (value <= -10001 && value >= -10004) {
        kind = M_OPERAND_INT;
        ref = &state->int_vars[-10001 - value];
    } else if (value <= -10005 && value >= -10008) {
        kind = M_OPERAND_FLOAT;
        ref = &state->float_vars[-10005 - value];
    } else if (value <= -10009 && value >= -10012) {
        kind = M_OPERAND_INT;
        ref = &state->int_vars[4 + (-10009 - value)];
    } else {
        switch (value) {
        case -10013:
            kind = M_OPERAND_READ_ONLY;
            m_Difficulty = g_Session->run.difficulty;
            ref = &m_Difficulty;
            break;
        case -10014:
            kind = M_OPERAND_READ_ONLY;
            m_Rank = g_Session->rank.value;
            ref = &m_Rank;
            break;
        case -10015:
            kind = M_OPERAND_FLOAT;
            ref = &enemy->move.pos.x;
            break;
        case -10016:
            kind = M_OPERAND_FLOAT;
            ref = &enemy->move.pos.y;
            break;
        case -10017:
            kind = M_OPERAND_FLOAT;
            ref = &enemy->move.pos.z;
            break;
        case -10018:
            m_PlayerPos = g_Player->pos;
            kind = M_OPERAND_READ_ONLY;
            ref = &m_PlayerPos.x;
            break;
        case -10019:
            m_PlayerPos = g_Player->pos;
            kind = M_OPERAND_READ_ONLY;
            ref = &m_PlayerPos.y;
            break;
        case -10020:
            m_PlayerPos = g_Player->pos;
            kind = M_OPERAND_READ_ONLY;
            ref = &m_PlayerPos.z;
            break;
        case -10021:
            m_PlayerAngle = Player_GetAngleFrom(enemy->move.pos);
            kind = M_OPERAND_READ_ONLY;
            ref = &m_PlayerAngle;
            break;
        case -10022:
            kind = M_OPERAND_INT;
            ref = &enemy->callbacks.timer.current;
            break;
        case -10023: {
            const VEC3 d = Vec3_Sub(g_Player->pos, enemy->move.pos);
            m_PlayerDistance = X87_Sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            kind = M_OPERAND_READ_ONLY;
            ref = &m_PlayerDistance;
            break;
        }
        case -10024:
            kind = M_OPERAND_INT;
            ref = &enemy->life;
            break;
        case -10025:
            m_ShotTypeOperand =
                g_Session->run.character * 2 + g_Session->run.shot_type;
            kind = M_OPERAND_INT;
            ref = &m_ShotTypeOperand;
            break;
        default:
            break;
        }
    }
    if (type != nullptr) {
        *type = kind;
    }
    return ref;
}

// Resolves a float operand: its value truncated to an int names the
// variable. A float operand that names an int variable reads its bits.
static void *M_ResolveFloat(
    ENEMY *const enemy, void *const operand, M_OPERAND *const type)
{
    int32_t value = X87_Ftol(M_LoadFloat(operand));
    void *const ref = M_Resolve(enemy, &value, type);
    return ref == &value ? operand : ref;
}

int32_t EnemyEcl_WrapInt(const int64_t value)
{
    return (int32_t)(uint32_t)(uint64_t)value;
}

float EnemyEcl_GetArgFloat(const ECL_INSTR *const instr, const int32_t index)
{
    return M_LoadFloat(&instr->args[index]);
}

int16_t EnemyEcl_GetArgShort(const ECL_INSTR *const instr, const int32_t index)
{
    const uint32_t word = (uint32_t)instr->args[index / 2];
    return (int16_t)(uint16_t)(word >> (16 * (index % 2)));
}

uint8_t EnemyEcl_GetArgByte(const ECL_INSTR *const instr, const int32_t index)
{
    const uint32_t word = (uint32_t)instr->args[index / 4];
    return (uint8_t)(word >> (8 * (index % 4)));
}

VEC3 EnemyEcl_GetArgVec3(const ECL_INSTR *const instr, const int32_t index)
{
    return (VEC3) {
        EnemyEcl_GetArgFloat(instr, index),
        EnemyEcl_GetArgFloat(instr, index + 1),
        EnemyEcl_GetArgFloat(instr, index + 2),
    };
}

float EnemyEcl_LerpRankFloat(const float low, const float high)
{
    return (float)g_Session->rank.value * (high - low) / 32.0f + low;
}

int32_t EnemyEcl_LerpRank(const int32_t low, const int32_t high)
{
    return g_Session->rank.value * (high - low) / 32 + low;
}

int32_t EnemyEcl_GetIntOperand(ENEMY *const enemy, void *const operand)
{
    return M_LoadInt(M_Resolve(enemy, operand, nullptr));
}

float EnemyEcl_GetFloatOperand(ENEMY *const enemy, void *const operand)
{
    return M_LoadFloat(M_ResolveFloat(enemy, operand, nullptr));
}

void EnemyEcl_StoreVar(ENEMY *const enemy, int32_t dst, void *const src)
{
    const void *const value = M_Resolve(enemy, src, nullptr);
    M_OPERAND type;
    void *const ref = M_Resolve(enemy, &dst, &type);
    if (type == M_OPERAND_INT || type == M_OPERAND_FLOAT) {
        memmove(ref, value, sizeof(int32_t));
    }
}

// Sets variable word 0 to word 1 op word 2, as ints or as floats by the
// type of word 0.
ECL_STEP EnemyEcl_Arith(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const ECL_OP op = (ECL_OP)instr->opcode;
    int32_t dst = instr->args[0];
    void *const a = &instr->args[1];
    void *const b = &instr->args[2];
    M_OPERAND type;
    void *const ref = M_Resolve(enemy, &dst, &type);
    if (type == M_OPERAND_INT) {
        const int64_t x = EnemyEcl_GetIntOperand(enemy, a);
        const int64_t y = EnemyEcl_GetIntOperand(enemy, b);
        switch (op) {
        case ECL_OP_ADD_INT:
        case ECL_OP_ADD_FLOAT:
            M_StoreInt(ref, EnemyEcl_WrapInt(x + y));
            break;
        case ECL_OP_SUB_INT:
        case ECL_OP_SUB_FLOAT:
            M_StoreInt(ref, EnemyEcl_WrapInt(x - y));
            break;
        case ECL_OP_MUL_INT:
        case ECL_OP_MUL_FLOAT:
            M_StoreInt(ref, EnemyEcl_WrapInt(x * y));
            break;
        case ECL_OP_DIV_INT:
        case ECL_OP_DIV_FLOAT:
            ASSERT(y != 0 && (x != INT32_MIN || y != -1));
            M_StoreInt(ref, (int32_t)(x / y));
            break;
        default:
            ASSERT(y != 0 && (x != INT32_MIN || y != -1));
            M_StoreInt(ref, (int32_t)(x % y));
            break;
        }
    } else if (type == M_OPERAND_FLOAT) {
        const float x = EnemyEcl_GetFloatOperand(enemy, a);
        const float y = EnemyEcl_GetFloatOperand(enemy, b);
        switch (op) {
        case ECL_OP_ADD_INT:
        case ECL_OP_ADD_FLOAT:
            M_StoreFloat(ref, x + y);
            break;
        case ECL_OP_SUB_INT:
        case ECL_OP_SUB_FLOAT:
            M_StoreFloat(ref, x - y);
            break;
        case ECL_OP_MUL_INT:
        case ECL_OP_MUL_FLOAT:
            M_StoreFloat(ref, x * y);
            break;
        case ECL_OP_DIV_INT:
        case ECL_OP_DIV_FLOAT:
            M_StoreFloat(ref, x / y);
            break;
        default:
            M_StoreFloat(ref, Math_Fmod(x, y));
            break;
        }
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Angle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    int32_t dst = instr->args[0];
    M_OPERAND type;
    void *const ref = M_Resolve(enemy, &dst, &type);
    if (type == M_OPERAND_FLOAT) {
        const float x1 = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
        const float y1 = EnemyEcl_GetFloatOperand(enemy, &instr->args[2]);
        const float x2 = EnemyEcl_GetFloatOperand(enemy, &instr->args[3]);
        const float y2 = EnemyEcl_GetFloatOperand(enemy, &instr->args[4]);
        M_StoreFloat(ref, X87_Atan2(y2 - y1, x2 - x1));
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetVar(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_StoreVar(enemy, instr->args[0], &instr->args[1]);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_NormalizeAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    float angle = M_LoadFloat(M_Resolve(enemy, &instr->args[0], nullptr));
    angle = Angle_AddNormalize(angle, 0.0f);
    EnemyEcl_StoreVar(enemy, instr->args[0], &angle);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const uint32_t range =
        (uint32_t)EnemyEcl_GetIntOperand(enemy, &instr->args[1]);
    int32_t value = (int32_t)Random_U32InRange(range);
    EnemyEcl_StoreVar(enemy, instr->args[0], &value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomIntFrom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const uint32_t range =
        (uint32_t)EnemyEcl_GetIntOperand(enemy, &instr->args[1]);
    const int32_t low = EnemyEcl_GetIntOperand(enemy, &instr->args[2]);
    int32_t value = (int32_t)Random_U32InRange(range);
    value = EnemyEcl_WrapInt((int64_t)value + low);
    EnemyEcl_StoreVar(enemy, instr->args[0], &value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float range = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    float value = Random_F32InRange(range);
    EnemyEcl_StoreVar(enemy, instr->args[0], &value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomFloatFrom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float range = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    const float low = EnemyEcl_GetFloatOperand(enemy, &instr->args[2]);
    float value = Random_F32InRange(range);
    value += low;
    EnemyEcl_StoreVar(enemy, instr->args[0], &value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_GetX(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_StoreVar(enemy, instr->args[0], &enemy->move.pos.x);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_GetY(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_StoreVar(enemy, instr->args[0], &enemy->move.pos.y);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_GetZ(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_StoreVar(enemy, instr->args[0], &enemy->move.pos.z);
    return ECL_STEP_NEXT;
}

// Writes the int bits of the operand whatever it names: a float, a
// read-only value, or the argument of the instruction itself.
ECL_STEP EnemyEcl_Increment(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const ECL_OP op = (ECL_OP)instr->opcode;
    void *const ref = M_Resolve(enemy, &instr->args[0], nullptr);
    const int64_t step = op == ECL_OP_INCREMENT ? 1 : -1;
    M_StoreInt(ref, EnemyEcl_WrapInt(M_LoadInt(ref) + step));
    if (ref == &m_Difficulty) {
        Session_SetDifficulty(m_Difficulty);
    } else if (ref == &m_Rank) {
        Session_SetRank(m_Rank);
    }
    return ECL_STEP_NEXT;
}
