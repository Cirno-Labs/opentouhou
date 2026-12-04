#include "th06/ecl/ecl.h"

#include "th06/anm.h"
#include "th06/bullet.h"
#include "th06/ecl/handlers.h"
#include "th06/effect.h"
#include "th06/enemy.h"
#include "th06/gui.h"
#include "th06/item.h"
#include "th06/player.h"
#include "th06/saves.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/translation.h"

#include <string.h>

#define M_MAX_DEPTH 7
#define M_FIRST_SCRIPT 0x100

// Tells where an operand points.
typedef enum {
    M_OPERAND_INT = 0, // a variable that holds an int
    M_OPERAND_FLOAT = 1, // a variable that holds a float
    M_OPERAND_READ_ONLY = 2,
    M_OPERAND_VALUE = 3, // the operand itself
} M_OPERAND;

// Runs instr, the instruction at *pc of enemy. Sets *pc to the target of
// a jump.
typedef ECL_STEP (*M_HANDLER)(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);

static const int32_t m_SpellCardBonuses[ECL_SPELL_CARD_COUNT] = {
    200000, 200000, 200000, 200000, 200000, 200000, 200000, 250000,
    250000, 250000, 250000, 250000, 250000, 250000, 300000, 300000,
    300000, 300000, 300000, 300000, 300000, 300000, 300000, 300000,
    300000, 300000, 300000, 300000, 300000, 300000, 300000, 300000,
    400000, 400000, 400000, 400000, 400000, 400000, 400000, 400000,
    500000, 500000, 500000, 500000, 500000, 500000, 600000, 600000,
    600000, 600000, 600000, 700000, 700000, 700000, 700000, 700000,
    700000, 700000, 700000, 700000, 700000, 700000, 700000, 700000,
};

static const uint32_t m_OrbitColors[0x1c] = {
    COLOR_ARGB(0xff, 0xf0, 0xf0, 0xf0), COLOR_ARGB(0xff, 0xf0, 0xf0, 0xf0),
    COLOR_ARGB(0xff, 0xff, 0xff, 0xff), COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0), COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xff), COLOR_ARGB(0xff, 0xff, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xff), COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff), COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xff), COLOR_ARGB(0xff, 0xe0, 0xff, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xff), COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0), COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0), COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0), COLOR_ARGB(0xff, 0xff, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xff, 0xe0), COLOR_ARGB(0xff, 0xff, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0), COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0), COLOR_ARGB(0xff, 0xff, 0xff, 0xff),
};

// Hold the values that operands -10013, -10014, -10021, -10023 and -10025
// point at. An increment of -10013 or -10014 goes on to the session.
static int32_t m_Difficulty;
static int32_t m_Rank;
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

static int32_t M_Wrap(const int64_t value)
{
    return (int32_t)(uint32_t)(uint64_t)value;
}

static float M_ArgFloat(const ECL_INSTR *const instr, const int32_t index)
{
    return M_LoadFloat(&instr->args[index]);
}

static int16_t M_ArgShort(const ECL_INSTR *const instr, const int32_t index)
{
    const uint32_t word = (uint32_t)instr->args[index / 2];
    return (int16_t)(uint16_t)(word >> (16 * (index % 2)));
}

static uint8_t M_ArgByte(const ECL_INSTR *const instr, const int32_t index)
{
    const uint32_t word = (uint32_t)instr->args[index / 4];
    return (uint8_t)(word >> (8 * (index % 4)));
}

static VEC3 M_ArgVec3(const ECL_INSTR *const instr, const int32_t index)
{
    return (VEC3) {
        M_ArgFloat(instr, index),
        M_ArgFloat(instr, index + 1),
        M_ArgFloat(instr, index + 2),
    };
}

static void M_SinCosScale(VEC3 *const v, const float angle, const float radius)
{
    X87_SinCosScale(angle, radius, &v->x, &v->y);
}

static float M_RankLerpFloat(const float low, const float high)
{
    return (float)g_Session->rank.value * (high - low) / 32.0f + low;
}

static int32_t M_RankLerp(const int32_t low, const int32_t high)
{
    return g_Session->rank.value * (high - low) / 32 + low;
}

// Returns the slot of the call stack at depth. A depth of -1 is the
// running state itself, as the stack follows it in memory in the
// original; a return at depth 0 reaches it.
static ECL_STATE *M_StackSlot(ENEMY *const enemy, const int32_t depth)
{
    ASSERT(depth >= -1 && depth < ENEMY_STACK_DEPTH);
    return depth < 0 ? &enemy->script.state : &enemy->script.stack[depth];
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
            kind = M_OPERAND_READ_ONLY;
            ref = &g_Player.pos.x;
            break;
        case -10019:
            kind = M_OPERAND_READ_ONLY;
            ref = &g_Player.pos.y;
            break;
        case -10020:
            kind = M_OPERAND_READ_ONLY;
            ref = &g_Player.pos.z;
            break;
        case -10021:
            m_PlayerAngle = Player_AngleFrom(enemy->move.pos);
            kind = M_OPERAND_READ_ONLY;
            ref = &m_PlayerAngle;
            break;
        case -10022:
            kind = M_OPERAND_INT;
            ref = &enemy->callbacks.timer.current;
            break;
        case -10023: {
            const VEC3 d = Vec3_Sub(g_Player.pos, enemy->move.pos);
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

static int32_t M_Int(ENEMY *const enemy, void *const operand)
{
    return M_LoadInt(M_Resolve(enemy, operand, nullptr));
}

static float M_Float(ENEMY *const enemy, void *const operand)
{
    return M_LoadFloat(M_ResolveFloat(enemy, operand, nullptr));
}

// Copies the bits of operand src into variable dst. A src that names a
// variable is read through it, even when it is a computed value whose
// bits happen to name one.
static void M_Set(ENEMY *const enemy, int32_t dst, void *const src)
{
    const void *const value = M_Resolve(enemy, src, nullptr);
    M_OPERAND type;
    void *const ref = M_Resolve(enemy, &dst, &type);
    if (type == M_OPERAND_INT || type == M_OPERAND_FLOAT) {
        memmove(ref, value, sizeof(int32_t));
    }
}

static LASER *M_GetLaser(const ENEMY *const enemy, const int32_t index)
{
    ASSERT(index >= 0 && index < ENEMY_LASER_COUNT);
    return enemy->shots.lasers[index];
}

// Runs pattern function func with arg, or with nullptr as the frame
// function.
static void M_RunPattern(
    ENEMY *const enemy, const ECL_FUNC func, const int32_t *const arg)
{
    if (func < 0 || func >= ECL_FUNC_COUNT) {
        LOG_FATAL("pattern function %d does not exist", func);
    }
    g_EclPatterns[func].run(enemy, arg);
}

// Saves the state at next, when the enemy keeps a call stack, and starts
// sub. A call counts its depth only with a call stack; an interrupt
// counts it in every case. Neither counts past M_MAX_DEPTH, so a deeper
// one overwrites the last slot.
static void M_Call(
    ENEMY *const enemy, const int32_t next, const int16_t sub,
    const bool is_interrupt)
{
    ECL_STATE *const state = &enemy->script.state;
    state->pc = next;
    if (!enemy->flags.no_call_stack) {
        *M_StackSlot(enemy, enemy->script.depth) = *state;
    }
    Ecl_StartSub(state, sub);
    if ((is_interrupt || !enemy->flags.no_call_stack)
        && enemy->script.depth < M_MAX_DEPTH) {
        enemy->script.depth++;
    }
}

// Starts the pending interrupt. The state saved for the return resumes
// after the instruction at pc, so a pending interrupt skips the
// instruction that was due next.
static void M_Interrupt(ENEMY *const enemy, const int32_t pc)
{
    const int32_t index = enemy->script.pending_interrupt;
    ASSERT(index >= 0 && index < ENEMY_INTERRUPT_COUNT);
    M_Call(enemy, pc + 1, (int16_t)enemy->script.interrupts[index], true);
    enemy->script.pending_interrupt = -1;
}

static bool M_Compare(const ECL_OP op, const int32_t compare)
{
    switch (op) {
    case ECL_OP_JUMP_LESS:
    case ECL_OP_CALL_LESS:
        return compare < 0;
    case ECL_OP_JUMP_LESS_EQUAL:
    case ECL_OP_CALL_LESS_EQUAL:
        return compare <= 0;
    case ECL_OP_JUMP_EQUAL:
    case ECL_OP_CALL_EQUAL:
        return compare == 0;
    case ECL_OP_JUMP_GREATER:
    case ECL_OP_CALL_GREATER:
        return compare > 0;
    case ECL_OP_JUMP_GREATER_EQUAL:
    case ECL_OP_CALL_GREATER_EQUAL:
        return compare >= 0;
    default:
        return compare != 0;
    }
}

// Returns -1, 0 or 1 as x is less than, equal to or greater than y.
static int32_t M_OrderInts(const int32_t x, const int32_t y)
{
    return x == y ? 0 : (x < y ? -1 : 1);
}

static void M_Move(ENEMY *const enemy)
{
    switch (enemy->flags.move) {
    case ENEMY_MOVE_ANGLE:
        enemy->move.angle =
            Angle_AddNormalize(enemy->move.angle, enemy->move.angular_velocity);
        enemy->move.speed = enemy->move.acceleration + enemy->move.speed;
        M_SinCosScale(
            &enemy->move.velocity, enemy->move.angle, enemy->move.speed);
        enemy->move.velocity.z = 0.0f;
        break;
    case ENEMY_MOVE_TO: {
        enemy->move.timer.current -= 1;
        float t =
            (float)enemy->move.timer.current / (float)enemy->move.duration;
        if (t >= 1.0f) {
            t = 1.0f;
        }
        switch (enemy->flags.ease) {
        case ENEMY_EASE_LINEAR:
            t = 1.0f - t;
            break;
        case ENEMY_EASE_OUT:
            t = 1.0f - t * t;
            break;
        case ENEMY_EASE_OUT4:
            t = 1.0f - t * t * t * t;
            break;
        case ENEMY_EASE_IN:
            t = 1.0f - t;
            t = t * t;
            break;
        case ENEMY_EASE_IN4:
            t = 1.0f - t;
            t = t * t * t * t;
            break;
        }
        enemy->move.velocity = Vec3_Sub(
            Vec3_Add(Vec3_Scale(enemy->move.delta, t), enemy->move.start),
            enemy->move.pos);
        enemy->move.angle =
            X87_Atan2(enemy->move.velocity.y, enemy->move.velocity.x);
        if (enemy->move.timer.current <= 0) {
            enemy->flags.move = ENEMY_MOVE_VELOCITY;
            enemy->move.pos = Vec3_Add(enemy->move.start, enemy->move.delta);
            enemy->move.velocity = (VEC3) {};
        }
        break;
    }
    default:
        break;
    }
}

static void M_Turn(ENEMY *const enemy)
{
    uint8_t facing = ENEMY_FACING_STILL;
    if (enemy->move.velocity.x < 0.0f) {
        facing = ENEMY_FACING_LEFT;
    } else if (enemy->move.velocity.x > 0.0f) {
        facing = ENEMY_FACING_RIGHT;
    }
    if (enemy->flags.facing == facing) {
        return;
    }
    int32_t script = enemy->turns.right;
    if (facing == ENEMY_FACING_LEFT) {
        script = enemy->turns.left;
    } else if (facing == ENEMY_FACING_STILL) {
        if (enemy->flags.facing == ENEMY_FACING_UNSET) {
            script = enemy->turns.still;
        } else if (enemy->flags.facing == ENEMY_FACING_LEFT) {
            script = enemy->turns.still_from_left;
        } else {
            script = enemy->turns.still_from_right;
        }
    }
    Anm_StartScript(&enemy->vm, script + M_FIRST_SCRIPT);
    enemy->flags.facing = facing;
}

// Sets variable word 0 to word 1 op word 2, as ints or as floats by the
// type of word 0.
ECL_STEP Ecl_Arith(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const ECL_OP op = (ECL_OP)instr->opcode;
    int32_t dst = instr->args[0];
    void *const a = &instr->args[1];
    void *const b = &instr->args[2];
    M_OPERAND type;
    void *const ref = M_Resolve(enemy, &dst, &type);
    if (type == M_OPERAND_INT) {
        const int64_t x = M_Int(enemy, a);
        const int64_t y = M_Int(enemy, b);
        switch (op) {
        case ECL_OP_ADD_INT:
        case ECL_OP_ADD_FLOAT:
            M_StoreInt(ref, M_Wrap(x + y));
            break;
        case ECL_OP_SUB_INT:
        case ECL_OP_SUB_FLOAT:
            M_StoreInt(ref, M_Wrap(x - y));
            break;
        case ECL_OP_MUL_INT:
        case ECL_OP_MUL_FLOAT:
            M_StoreInt(ref, M_Wrap(x * y));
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
        const float x = M_Float(enemy, a);
        const float y = M_Float(enemy, b);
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

ECL_STEP Ecl_Angle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    int32_t dst = instr->args[0];
    M_OPERAND type;
    void *const ref = M_Resolve(enemy, &dst, &type);
    if (type == M_OPERAND_FLOAT) {
        const float x1 = M_Float(enemy, &instr->args[1]);
        const float y1 = M_Float(enemy, &instr->args[2]);
        const float x2 = M_Float(enemy, &instr->args[3]);
        const float y2 = M_Float(enemy, &instr->args[4]);
        M_StoreFloat(ref, X87_Atan2(y2 - y1, x2 - x1));
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_MoveAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t duration = instr->args[0];
    const float angle = M_Float(enemy, &instr->args[1]);
    const float speed = M_ArgFloat(instr, 2);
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

ECL_STEP Ecl_MoveTo(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float x = M_Float(enemy, &instr->args[1]);
    const float y = M_Float(enemy, &instr->args[2]);
    const float z = M_Float(enemy, &instr->args[3]);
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
ECL_STEP Ecl_MoveTime(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t duration = instr->args[0];
    const float angle = M_Float(enemy, &enemy->move.angle);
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
ECL_STEP Ecl_RandomAngleInBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float low = M_ArgFloat(instr, 0);
    const float high = M_ArgFloat(instr, 1);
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

ECL_STEP Ecl_Fire(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    BULLET_SHOOTER *const shooter = &enemy->shots.shooter;
    shooter->type = M_ArgShort(instr, 0);
    shooter->aim = (BULLET_AIM)(instr->opcode - ECL_OP_FIRE_FAN_AT_PLAYER);
    shooter->columns = (int16_t)M_Int(enemy, &instr->args[1]);
    shooter->columns = (int16_t)(shooter->columns
                                 + M_RankLerp(
                                     enemy->shots.rank_columns_low,
                                     enemy->shots.rank_columns_high));
    if (shooter->columns <= 0) {
        shooter->columns = 1;
    }
    shooter->rows = (int16_t)M_Int(enemy, &instr->args[2]);
    shooter->rows =
        (int16_t)(shooter->rows
                  + M_RankLerp(
                      enemy->shots.rank_rows_low, enemy->shots.rank_rows_high));
    if (shooter->rows <= 0) {
        shooter->rows = 1;
    }
    shooter->pos = Vec3_Add(enemy->move.pos, enemy->shots.offset);
    shooter->angle1 = M_Float(enemy, &instr->args[5]);
    shooter->angle1 = Angle_AddNormalize(shooter->angle1, 0.0f);
    shooter->speed1 = M_Float(enemy, &instr->args[3]);
    if (shooter->speed1 != 0.0f) {
        shooter->speed1 += M_RankLerpFloat(
            enemy->shots.rank_speed_low, enemy->shots.rank_speed_high);
        if (shooter->speed1 < 0.3f) {
            shooter->speed1 = 0.3f;
        }
    }
    shooter->angle2 = M_Float(enemy, &instr->args[6]);
    shooter->speed2 = M_Float(enemy, &instr->args[4]);
    shooter->speed2 +=
        M_RankLerpFloat(
            enemy->shots.rank_speed_low, enemy->shots.rank_speed_high)
        / 2.0f;
    if (shooter->speed2 < 0.3f) {
        shooter->speed2 = 0.3f;
    }
    shooter->flags = instr->args[7];
    int32_t color = M_ArgShort(instr, 1);
    shooter->color = (int16_t)M_Int(enemy, &color);
    if (!enemy->flags.hold_fire) {
        Bullet_FirePattern(shooter);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SpawnLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    BULLET_SHOOTER *const shooter = &enemy->shots.laser_shooter;
    shooter->pos = Vec3_Add(enemy->move.pos, enemy->shots.offset);
    shooter->type = M_ArgShort(instr, 0);
    shooter->color = M_ArgShort(instr, 1);
    shooter->angle1 = M_Float(enemy, &instr->args[1]);
    shooter->speed1 = M_Float(enemy, &instr->args[2]);
    shooter->ex_floats[0] = M_Float(enemy, &instr->args[3]);
    shooter->ex_floats[1] = M_Float(enemy, &instr->args[4]);
    shooter->ex_floats[2] = M_Float(enemy, &instr->args[5]);
    shooter->ex_floats[3] = M_ArgFloat(instr, 6);
    shooter->ex_ints[0] = instr->args[7];
    shooter->ex_ints[1] = instr->args[8];
    shooter->ex_ints[2] = instr->args[9];
    shooter->ex_ints[3] = instr->args[10];
    shooter->laser_end_hit_frames = (uint32_t)instr->args[11];
    shooter->flags = instr->args[12];
    shooter->aim = instr->opcode == ECL_OP_LASER_AT_PLAYER
        ? BULLET_AIM_FAN_AT_PLAYER
        : BULLET_AIM_FAN;
    ASSERT(
        enemy->shots.laser_index >= 0
        && enemy->shots.laser_index < ENEMY_LASER_COUNT);
    enemy->shots.lasers[enemy->shots.laser_index] = Bullet_SpawnLaser(shooter);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_StartSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The name is translated only where it is drawn. The record of the
    // card keeps the ECL's name, because the score file checks its bytes.
    Gui_ShowSpellCardName(
        M_ArgShort(instr, 0),
        Translation_GetSpellName(M_ArgShort(instr, 1), instr->text));
    const int32_t index = M_ArgShort(instr, 1);
    ASSERT(index >= 0 && index < ECL_SPELL_CARD_COUNT);
    Enemy_StartSpellCard(index, m_SpellCardBonuses[index]);
    Bullet_ClearAllToItems();
    Stage_StartSpellCard();
    enemy->shots.rank_speed_low = -0.5f;
    enemy->shots.rank_speed_high = 0.5f;
    enemy->shots.rank_columns_low = 0;
    enemy->shots.rank_columns_high = 0;
    enemy->shots.rank_rows_low = 0;
    enemy->shots.rank_rows_high = 0;
    if (!g_Session->run.in_replay) {
        Saves_AddSpellCardAttempt(
            g_Enemies->spell_card.index, instr->text,
            g_Enemies->spell_card.bonus);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_EndSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (g_Enemies->spell_card.state != ENEMY_SPELL_NONE) {
        Gui_EndSpellCardName();
        if (g_Enemies->spell_card.state == ENEMY_SPELL_RUNNING) {
            Bullet_ClearAllWithBonus(0x3200, true);
            if (g_Enemies->spell_card.capturable) {
                const int32_t bonus = g_Enemies->spell_card.bonus
                    + g_Enemies->spell_card.bonus * g_Gui->boss.seconds / 10;
                Gui_ShowSpellCardBonus(bonus);
                Session_AddScore((uint32_t)bonus);
                if (!g_Session->run.in_replay) {
                    Saves_AddSpellCardCapture(
                        g_Enemies->spell_card.index,
                        g_Session->run.character * 2
                            + g_Session->run.shot_type);
                }
                Session_AddSpellCardCapture();
            }
        }
        Enemy_EndSpellCard();
    }
    Stage_EndSpellCard();
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_Spawn(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    VEC3 pos = M_ArgVec3(instr, 1);
    pos.x = M_Float(enemy, &pos.x);
    pos.y = M_Float(enemy, &pos.y);
    pos.z = M_Float(enemy, &pos.z);
    Enemy_Spawn(
        instr->args[0], pos, M_ArgShort(instr, 8), M_ArgShort(instr, 9),
        instr->args[5]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetBoss(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = instr->args[0];
    if (index >= 0) {
        ASSERT(index < ENEMY_BOSS_COUNT);
        Enemy_AssignBoss(index, enemy);
        Gui_ShowBoss();
        enemy->flags.boss = true;
        enemy->boss_index = (uint8_t)index;
    } else {
        Gui_HideBoss();
        ASSERT(enemy->boss_index < ENEMY_BOSS_COUNT);
        Enemy_AssignBoss(enemy->boss_index, nullptr);
        enemy->flags.boss = false;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_AddOrbit(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(
        instr->args[0] >= 0
        && instr->args[0] < (int32_t)ARRAY_SIZE(m_OrbitColors));
    ASSERT(enemy->orbits.count >= 0 && enemy->orbits.count < ENEMY_ORBIT_COUNT);
    EFFECT *const effect = Effect_Spawn(
        EFFECT_ORBIT, enemy->move.pos, 1, m_OrbitColors[instr->args[0]]);
    enemy->orbits.effects[enemy->orbits.count] = effect;
    effect->axis = M_ArgVec3(instr, 1);
    enemy->orbits.radius = M_ArgFloat(instr, 4);
    enemy->orbits.count++;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_DropItems(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t count = instr->args[0];
    for (int32_t i = 0; i < count; i++) {
        VEC3 pos = enemy->move.pos;
        pos.x += Random_F32InRange(144.0f) - 72.0f;
        pos.y += Random_F32InRange(144.0f) - 72.0f;
        if (g_Session->player.power < 0x80) {
            Item_Spawn(pos, i == 0 ? ITEM_BIG_POWER : ITEM_POWER, ITEM_FALLING);
        } else {
            Item_Spawn(pos, ITEM_POINT, ITEM_FALLING);
        }
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_Nop(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    return ECL_STEP_NEXT;
}

// Jumps to the target of instr at the time in word 0.
ECL_STEP Ecl_Jump(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.state.timer.current = instr->args[0];
    *pc = instr->target;
    return ECL_STEP_JUMP;
}

ECL_STEP Ecl_Delete(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    return ECL_STEP_DELETE;
}

ECL_STEP Ecl_Loop(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    int32_t value = M_Wrap((int64_t)M_Int(enemy, &instr->args[2]) - 1);
    M_Set(enemy, instr->args[2], &value);
    if (value <= 0) {
        return ECL_STEP_NEXT;
    }
    return Ecl_Jump(enemy, instr, pc);
}

ECL_STEP Ecl_SetVar(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_Set(enemy, instr->args[0], &instr->args[1]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_NormalizeAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    float angle = M_LoadFloat(M_Resolve(enemy, &instr->args[0], nullptr));
    angle = Angle_AddNormalize(angle, 0.0f);
    M_Set(enemy, instr->args[0], &angle);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_RandomInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const uint32_t range = (uint32_t)M_Int(enemy, &instr->args[1]);
    int32_t value = (int32_t)Random_U32InRange(range);
    M_Set(enemy, instr->args[0], &value);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_RandomIntFrom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const uint32_t range = (uint32_t)M_Int(enemy, &instr->args[1]);
    const int32_t low = M_Int(enemy, &instr->args[2]);
    int32_t value = (int32_t)Random_U32InRange(range);
    value = M_Wrap((int64_t)value + low);
    M_Set(enemy, instr->args[0], &value);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_RandomFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float range = M_Float(enemy, &instr->args[1]);
    float value = Random_F32InRange(range);
    M_Set(enemy, instr->args[0], &value);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_RandomFloatFrom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float range = M_Float(enemy, &instr->args[1]);
    const float low = M_Float(enemy, &instr->args[2]);
    float value = Random_F32InRange(range);
    value += low;
    M_Set(enemy, instr->args[0], &value);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_GetX(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_Set(enemy, instr->args[0], &enemy->move.pos.x);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_GetY(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_Set(enemy, instr->args[0], &enemy->move.pos.y);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_GetZ(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_Set(enemy, instr->args[0], &enemy->move.pos.z);
    return ECL_STEP_NEXT;
}

// Writes the int bits of the operand whatever it names: a float, a
// read-only value, or the argument of the instruction itself.
ECL_STEP Ecl_Increment(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const ECL_OP op = (ECL_OP)instr->opcode;
    void *const ref = M_Resolve(enemy, &instr->args[0], nullptr);
    const int64_t step = op == ECL_OP_INCREMENT ? 1 : -1;
    M_StoreInt(ref, M_Wrap(M_LoadInt(ref) + step));
    if (ref == &m_Difficulty) {
        Session_SetDifficulty(m_Difficulty);
    } else if (ref == &m_Rank) {
        Session_SetRank(m_Rank);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_CompareInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    const int32_t x = M_Int(enemy, &instr->args[0]);
    const int32_t y = M_Int(enemy, &instr->args[1]);
    state->compare = M_OrderInts(x, y);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_CompareFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    const float a = M_Float(enemy, &instr->args[0]);
    const float b = M_Float(enemy, &instr->args[1]);
    state->compare = a == b ? 0 : (a < b ? -1 : 1);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_JumpIf(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    const ECL_OP op = (ECL_OP)instr->opcode;
    if (!M_Compare(op, state->compare)) {
        return ECL_STEP_NEXT;
    }
    return Ecl_Jump(enemy, instr, pc);
}

ECL_STEP Ecl_CallSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    M_Call(enemy, *pc + 1, (int16_t)instr->args[0], false);
    state->int_vars[0] = instr->args[1];
    state->float_vars[0] = M_ArgFloat(instr, 2);
    return ECL_STEP_RESTART;
}

ECL_STEP Ecl_CallIf(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const ECL_OP op = (ECL_OP)instr->opcode;
    if (!M_Compare(
            op, M_OrderInts(M_Int(enemy, &instr->args[3]), instr->args[4]))) {
        return ECL_STEP_NEXT;
    }
    return Ecl_CallSub(enemy, instr, pc);
}

// Pops the stack also without a call stack, which then restores what
// an earlier call saved.
ECL_STEP Ecl_Return(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    enemy->script.depth--;
    *state = *M_StackSlot(enemy, enemy->script.depth);
    return ECL_STEP_RESTART;
}

ECL_STEP Ecl_StartScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Anm_StartScript(&enemy->vm, instr->args[0] + M_FIRST_SCRIPT);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_StartSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(instr->args[0] >= 0 && instr->args[0] < ENEMY_SPRITE_COUNT);
    Anm_StartScript(
        &enemy->vms[instr->args[0]], instr->args[1] + M_FIRST_SCRIPT);
    return ECL_STEP_NEXT;
}

// Resolves each component in place, so a component that names a
// component of the position reads the value just copied into it.
ECL_STEP Ecl_SetPos(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const VEC3 previous = enemy->move.pos;
    enemy->move.pos = M_ArgVec3(instr, 0);
    enemy->move.pos.x = M_Float(enemy, &enemy->move.pos.x);
    enemy->move.pos.y = M_Float(enemy, &enemy->move.pos.y);
    enemy->move.pos.z = M_Float(enemy, &enemy->move.pos.z);
    Enemy_ClampPos(enemy);
    if (enemy->move.pos.x != previous.x || enemy->move.pos.y != previous.y
        || enemy->move.pos.z != previous.z) {
        Enemy_RenewPresentation(enemy);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.velocity = M_ArgVec3(instr, 0);
    enemy->move.velocity.x = M_Float(enemy, &enemy->move.velocity.x);
    enemy->move.velocity.y = M_Float(enemy, &enemy->move.velocity.y);
    enemy->move.velocity.z = M_Float(enemy, &enemy->move.velocity.z);
    enemy->flags.move = ENEMY_MOVE_VELOCITY;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetAngleSpeed(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angle = M_Float(enemy, &instr->args[0]);
    enemy->move.speed = M_Float(enemy, &instr->args[1]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetAngularVelocity(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angular_velocity = M_Float(enemy, &instr->args[0]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_AimAtPlayer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.angle =
        Player_AngleFrom(enemy->move.pos) + M_ArgFloat(instr, 0);
    enemy->move.speed = M_Float(enemy, &instr->args[1]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetSpeed(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.speed = M_Float(enemy, &instr->args[0]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetAcceleration(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.acceleration = M_Float(enemy, &instr->args[0]);
    enemy->flags.move = ENEMY_MOVE_ANGLE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetShotExtras(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    for (int32_t i = 0; i < 4; i++) {
        enemy->shots.shooter.ex_ints[i] = M_Int(enemy, &instr->args[i]);
    }
    for (int32_t i = 0; i < 4; i++) {
        enemy->shots.shooter.ex_floats[i] = M_Float(enemy, &instr->args[4 + i]);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetDeathEffects(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->death.effect = M_ArgByte(instr, 0);
    enemy->death.particle_color = M_ArgByte(instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetInterval(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.interval = instr->args[0];
    enemy->shots.interval +=
        M_RankLerp(enemy->shots.interval / 5, -enemy->shots.interval / 5);
    Timer_Set(&enemy->shots.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetIntervalRandom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.interval = instr->args[0];
    enemy->shots.interval +=
        M_RankLerp(enemy->shots.interval / 5, -enemy->shots.interval / 5);
    if (enemy->shots.interval != 0) {
        Timer_Set(
            &enemy->shots.timer,
            (int32_t)Random_U32InRange((uint32_t)enemy->shots.interval));
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_HoldFire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hold_fire = true;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_ReleaseFire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hold_fire = false;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_FireAgain(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.shooter.pos = Vec3_Add(enemy->move.pos, enemy->shots.offset);
    Bullet_FirePattern(&enemy->shots.shooter);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetShotOffset(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.offset.x = M_Float(enemy, &instr->args[0]);
    enemy->shots.offset.y = M_Float(enemy, &instr->args[1]);
    enemy->shots.offset.z = M_Float(enemy, &instr->args[2]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetLaserIndex(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.laser_index = M_Int(enemy, &instr->args[0]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_TurnLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    if (laser != nullptr) {
        laser->angle = laser->angle + M_Float(enemy, &instr->args[1]);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_AimLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    if (laser != nullptr) {
        laser->angle =
            Player_AngleFrom(laser->pos) + M_Float(enemy, &instr->args[1]);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_MoveLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    if (laser != nullptr) {
        laser->pos = Vec3_Add(enemy->move.pos, M_ArgVec3(instr, 1));
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_TestLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    const LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    state->compare = laser != nullptr && laser->active ? 0 : 1;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_EndLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    if (laser != nullptr && laser->active && laser->state < LASER_ENDING) {
        laser->state = LASER_ENDING;
        Timer_Set(&laser->timer, 0);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_ForgetLasers(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    for (int32_t i = 0; i < ENEMY_LASER_COUNT; i++) {
        enemy->shots.lasers[i] = nullptr;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->move.bounds_min =
        (VEC2) { M_ArgFloat(instr, 0), M_ArgFloat(instr, 1) };
    enemy->move.bounds_max =
        (VEC2) { M_ArgFloat(instr, 2), M_ArgFloat(instr, 3) };
    enemy->flags.clamp_pos = true;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_ClearBounds(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.clamp_pos = false;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_RandomAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float low = M_ArgFloat(instr, 0);
    const float high = M_ArgFloat(instr, 1);
    enemy->move.angle = Random_F32InRange(high - low) + low;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetTurns(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->turns.still = M_ArgShort(instr, 0);
    enemy->turns.still_from_left = M_ArgShort(instr, 1);
    enemy->turns.still_from_right = M_ArgShort(instr, 2);
    enemy->turns.left = M_ArgShort(instr, 3);
    enemy->turns.right = M_ArgShort(instr, 4);
    enemy->flags.facing = ENEMY_FACING_UNSET;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->hitbox_size = M_ArgVec3(instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetContactDamage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.contact_damage = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetTakesDamage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.takes_damage = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_PlaySound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Sound_Queue(instr->args[0]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetDeath(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.death = (ENEMY_DEATH)(instr->args[0] & 7);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetDeathSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.death_sub = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetInterrupt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(instr->args[1] >= 0 && instr->args[1] < ENEMY_INTERRUPT_COUNT);
    enemy->script.interrupts[instr->args[1]] = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_InterruptSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.pending_interrupt = instr->args[0];
    M_Interrupt(enemy, *pc);
    return ECL_STEP_RESTART;
}

ECL_STEP Ecl_SetLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->max_life = instr->args[0];
    enemy->life = enemy->max_life;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetCallbackTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Timer_Set(&enemy->callbacks.timer, instr->args[0]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetLifeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.life = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetLifeCallbackSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.life_sub = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetTimeCallback(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time = instr->args[0];
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetTimeCallbackSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time_sub = instr->args[0];
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetShootable(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.shootable = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SpawnEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Effect_Spawn(
        (EFFECT_TYPE)instr->args[0], enemy->move.pos, instr->args[1],
        (uint32_t)instr->args[2]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetRotateSprite(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.rotate_sprite = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_CallFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_RunPattern(enemy, (ECL_FUNC)instr->args[0], &instr->args[1]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetFrameFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    state->frame_func =
        instr->args[0] >= 0 ? (ECL_FUNC)instr->args[0] : ECL_FUNC_NONE;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_AddTime(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    state->timer.current =
        M_Wrap((int64_t)state->timer.current + M_Int(enemy, &instr->args[0]));
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_DropItem(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Item_Spawn(enemy->move.pos, (ITEM_TYPE)instr->args[0], ITEM_FALLING);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_ResumeStage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Stage_Resume();
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetBossLives(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Gui_ShowBossLives(instr->args[0]);
    Session_AddProgressFrames(1800);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_KillAll(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Enemy_KillAll();
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_InterruptScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->vm.pending_interrupt = M_ArgShort(instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_InterruptSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(instr->args[0] >= 0 && instr->args[0] < ENEMY_SPRITE_COUNT);
    enemy->vms[instr->args[0]].pending_interrupt = M_ArgShort(instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_ClearBullets(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Bullet_ClearAllToItems();
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetShotSound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (instr->args[0] >= 0) {
        enemy->shots.shooter.sound = instr->args[0];
        enemy->shots.shooter.flags |= BULLET_FLAG_SOUND;
    } else {
        enemy->shots.shooter.flags &= ~BULLET_FLAG_SOUND;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetNoCallStack(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.no_call_stack = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetRankGrowth(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.rank_speed_low = M_ArgFloat(instr, 0);
    enemy->shots.rank_speed_high = M_ArgFloat(instr, 1);
    enemy->shots.rank_columns_low = (int16_t)instr->args[2];
    enemy->shots.rank_columns_high = (int16_t)instr->args[3];
    enemy->shots.rank_rows_low = (int16_t)instr->args[4];
    enemy->shots.rank_rows_high = (int16_t)instr->args[5];
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetHidden(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hidden = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_DeathSubOnTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->callbacks.time_sub = enemy->script.death_sub;
    Timer_Set(&enemy->callbacks.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetKeepSpellCard(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.keep_spell_card = (instr->args[0] & 1) != 0;
    return ECL_STEP_NEXT;
}

static const M_HANDLER m_Handlers[ECL_OP_COUNT] = {
#define M_ENTRY(name, value, handler) [ECL_OP_##name] = Ecl_##handler,
    ECL_OPS(M_ENTRY)
#undef M_ENTRY
};

void Ecl_StartSub(ECL_STATE *const state, const int16_t sub)
{
    ASSERT(Ecl_IsSub(sub));
    state->pc = 0;
    Timer_Set(&state->timer, 0);
    state->sub = sub;
}

ECL_RUN Ecl_RunEnemy(ENEMY *const enemy)
{
    ECL_STATE *const state = &enemy->script.state;
    int32_t pc;
restart:
    pc = state->pc;
    if (enemy->script.pending_interrupt >= 0) {
        M_Interrupt(enemy, pc);
        goto restart;
    }
    while (true) {
        ECL_INSTR *const instr = Ecl_GetInstr(state->sub, pc);
        if (state->timer.current != instr->time) {
            break;
        }
        ASSERT(instr->time != -1);
        const uint32_t difficulty = (uint32_t)1
            << ((uint32_t)g_Session->run.difficulty & 31);
        if ((instr->difficulty_mask & difficulty) == 0) {
            pc++;
            continue;
        }
        switch (m_Handlers[instr->opcode](enemy, instr, &pc)) {
        case ECL_STEP_NEXT:
            pc++;
            break;
        case ECL_STEP_JUMP:
            break;
        case ECL_STEP_RESTART:
            goto restart;
        case ECL_STEP_DELETE:
            return ECL_RUN_DELETE;
        }
    }
    M_Move(enemy);
    if (enemy->life > 0) {
        if (enemy->shots.interval > 0) {
            Timer_Tick(&enemy->shots.timer);
            if (enemy->shots.timer.current >= enemy->shots.interval) {
                enemy->shots.shooter.pos =
                    Vec3_Add(enemy->move.pos, enemy->shots.offset);
                Bullet_FirePattern(&enemy->shots.shooter);
                Timer_Set(&enemy->shots.timer, 0);
            }
        }
        if (enemy->turns.left >= 0) {
            M_Turn(enemy);
        }
        if (state->frame_func != ECL_FUNC_NONE) {
            M_RunPattern(enemy, state->frame_func, nullptr);
        }
    }
    state->pc = pc;
    Timer_Tick(&state->timer);
    return ECL_RUN_CONTINUE;
}
