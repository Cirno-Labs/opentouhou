#include "th06/enemy/ecl/vm.h"

#include "th06/anm.h"
#include "th06/bullet_pool.h"
#include "th06/enemy/ecl/vars.h"
#include "th06/enemy/pool.h"
#include "th06/session.h"
#include "th06/stage.h"

#include "core/base/assert.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#define M_MAX_DEPTH 7

// Runs instr, the instruction at *pc of enemy. Sets *pc to the target of
// a jump.
typedef ECL_STEP (*M_HANDLER)(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);

static void M_SinCosScale(VEC3 *const v, const float angle, const float radius)
{
    X87_SinCosScale(angle, radius, &v->x, &v->y);
}

// Returns the slot of the call stack at depth. A depth of -1 is the
// running state itself, as the stack follows it in memory in the
// original; a return at depth 0 reaches it.
static ECL_STATE *M_StackSlot(ENEMY *const enemy, const int32_t depth)
{
    ASSERT(depth >= -1 && depth < ENEMY_STACK_DEPTH);
    return depth < 0 ? &enemy->script.state : &enemy->script.stack[depth];
}

// Runs pattern function func with arg, or with nullptr as the frame
// function.
static void M_RunPattern(
    ENEMY *const enemy, const ECL_FUNC func, const int32_t *const arg)
{
    if (func < 0 || func >= ECL_FUNC_COUNT) {
        LOG_FATAL("pattern function %d does not exist", func);
    }
    g_EnemyEclPatterns[func].run(enemy, arg);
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
    EnemyEcl_StartSub(state, sub);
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
    Anm_StartScript(&enemy->vm, script + ECL_FIRST_SCRIPT);
    enemy->flags.facing = facing;
}

ECL_STEP EnemyEcl_Nop(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    return ECL_STEP_NEXT;
}

// Jumps to the target of instr at the time in word 0.
ECL_STEP EnemyEcl_Jump(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.state.timer.current = instr->args[0];
    *pc = instr->target;
    return ECL_STEP_JUMP;
}

ECL_STEP EnemyEcl_Delete(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    return ECL_STEP_DELETE;
}

ECL_STEP EnemyEcl_Loop(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    int32_t value = EnemyEcl_WrapInt(
        (int64_t)EnemyEcl_GetIntOperand(enemy, &instr->args[2]) - 1);
    EnemyEcl_StoreVar(enemy, instr->args[2], &value);
    if (value <= 0) {
        return ECL_STEP_NEXT;
    }
    return EnemyEcl_Jump(enemy, instr, pc);
}

ECL_STEP EnemyEcl_CompareInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    const int32_t x = EnemyEcl_GetIntOperand(enemy, &instr->args[0]);
    const int32_t y = EnemyEcl_GetIntOperand(enemy, &instr->args[1]);
    state->compare = M_OrderInts(x, y);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_CompareFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    const float a = EnemyEcl_GetFloatOperand(enemy, &instr->args[0]);
    const float b = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    state->compare = a == b ? 0 : (a < b ? -1 : 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_JumpIf(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    const ECL_OP op = (ECL_OP)instr->opcode;
    if (!M_Compare(op, state->compare)) {
        return ECL_STEP_NEXT;
    }
    return EnemyEcl_Jump(enemy, instr, pc);
}

ECL_STEP EnemyEcl_CallSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    M_Call(enemy, *pc + 1, (int16_t)instr->args[0], false);
    state->int_vars[0] = instr->args[1];
    state->float_vars[0] = EnemyEcl_GetArgFloat(instr, 2);
    return ECL_STEP_RESTART;
}

ECL_STEP EnemyEcl_CallIf(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const ECL_OP op = (ECL_OP)instr->opcode;
    if (!M_Compare(
            op,
            M_OrderInts(
                EnemyEcl_GetIntOperand(enemy, &instr->args[3]),
                instr->args[4]))) {
        return ECL_STEP_NEXT;
    }
    return EnemyEcl_CallSub(enemy, instr, pc);
}

// Pops the stack also without a call stack, which then restores what
// an earlier call saved.
ECL_STEP EnemyEcl_Return(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    enemy->script.depth--;
    *state = *M_StackSlot(enemy, enemy->script.depth);
    return ECL_STEP_RESTART;
}

ECL_STEP EnemyEcl_InterruptSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.pending_interrupt = instr->args[0];
    M_Interrupt(enemy, *pc);
    return ECL_STEP_RESTART;
}

ECL_STEP EnemyEcl_CallFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_RunPattern(enemy, (ECL_FUNC)instr->args[0], &instr->args[1]);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetFrameFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    state->frame_func =
        instr->args[0] >= 0 ? (ECL_FUNC)instr->args[0] : ECL_FUNC_NONE;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AddTime(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    state->timer.current = EnemyEcl_WrapInt(
        (int64_t)state->timer.current
        + EnemyEcl_GetIntOperand(enemy, &instr->args[0]));
    return ECL_STEP_NEXT;
}

static const M_HANDLER m_Handlers[ECL_OP_COUNT] = {
#define M_ENTRY(name, value, handler) [ECL_OP_##name] = EnemyEcl_##handler,
    ECL_OPS(M_ENTRY)
#undef M_ENTRY
};

void EnemyEcl_StartSub(ECL_STATE *const state, const int16_t sub)
{
    ASSERT(EnemyEcl_IsSub(sub));
    state->pc = 0;
    Timer_Set(&state->timer, 0);
    state->sub = sub;
}

ECL_RUN EnemyEcl_RunEnemy(ENEMY *const enemy)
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
        ECL_INSTR *const instr = EnemyEcl_GetInstr(state->sub, pc);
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
                BulletPool_FirePattern(&enemy->shots.shooter);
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
