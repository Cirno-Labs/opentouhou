#include "th07/enemy/ecl/vm.h"

#include "th07/anm.h"
#include "th07/bullet_pool.h"
#include "th07/enemy/ecl/vars.h"
#include "th07/enemy/pool.h"
#include "th07/game_time.h"
#include "th07/player.h"
#include "th07/session.h"
#include "th07/stage.h"

#include "core/base/assert.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#define M_MAX_DEPTH 15
#define M_TURN_SPEED 0.01f
#define M_HIDDEN_SPELL_CARDS 0x76
#define M_STAGE_EXTRA 7

// Runs instr, the instruction at *pc of enemy. Sets *pc to the target of
// a jump.
typedef ECL_STEP (*M_HANDLER)(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);

// Returns the slot of the call stack at depth. A depth of -1 is the
// running state itself, which the stack follows in memory in the
// original; a return at depth 0 reaches it.
static ECL_STATE *M_StackSlot(ENEMY *const enemy, const int32_t depth)
{
    ASSERT(depth >= -1 && depth < ENEMY_STACK_DEPTH);
    return depth < 0 ? &enemy->script.state : &enemy->script.stack[depth];
}

// Saves the state to resume at next, when the enemy keeps a call stack,
// and starts the pending interrupt. Unlike a call, an interrupt counts its
// depth also without a call stack.
static void M_Interrupt(ENEMY *const enemy, const int32_t next)
{
    ECL_STATE *const state = &enemy->script.state;
    state->pc = next;
    if (!enemy->flags.no_call_stack) {
        *M_StackSlot(enemy, enemy->script.depth) = *state;
    }
    const int32_t index = enemy->script.pending_interrupt;
    ASSERT(index >= 0 && index < ENEMY_INTERRUPT_COUNT);
    EnemyEcl_StartSub(state, (int16_t)enemy->script.interrupts[index]);
    if (enemy->script.depth < M_MAX_DEPTH) {
        enemy->script.depth++;
    }
    enemy->script.pending_interrupt = -1;
}

static void M_Call(ENEMY *const enemy, const int32_t next, const int16_t sub)
{
    ECL_STATE *const state = &enemy->script.state;
    state->pc = next;
    if (!enemy->flags.no_call_stack) {
        *M_StackSlot(enemy, enemy->script.depth) = *state;
    }
    EnemyEcl_StartSub(state, sub);
    EnemyEcl_CopySharedVars(&state->vars);
    if (!enemy->flags.no_call_stack && enemy->script.depth < M_MAX_DEPTH) {
        enemy->script.depth++;
    }
}

// Starts the periodic call when it is due. Returns whether it started.
static bool M_StartPeriodic(ENEMY *const enemy)
{
    if (enemy->script.periodic.sub < 0) {
        return false;
    }
    Timer_TickAt(&enemy->script.periodic.timer, GameTime_GetSpeed());
    if (enemy->script.periodic.timer.current
        < enemy->script.periodic.interval.current) {
        return false;
    }
    ECL_STATE *const state = &enemy->script.state;
    Timer_Set(&enemy->script.periodic.timer, 0);
    *M_StackSlot(enemy, enemy->script.depth) = *state;
    state->vars = enemy->script.periodic.vars;
    EnemyEcl_StartSub(state, (int16_t)enemy->script.periodic.sub);
    if (enemy->script.depth < M_MAX_DEPTH) {
        enemy->script.depth++;
    }
    state->in_timed_call = true;
    return true;
}

static bool M_CompareInts(
    const int16_t opcode, const int32_t a, const int32_t b)
{
    switch (opcode) {
    case ECL_OP_JUMP_EQUAL_INT:
        return a == b;
    case ECL_OP_JUMP_NOT_EQUAL_INT:
        return a != b;
    case ECL_OP_JUMP_LESS_INT:
        return a < b;
    case ECL_OP_JUMP_LESS_EQUAL_INT:
        return a <= b;
    case ECL_OP_JUMP_GREATER_INT:
        return a > b;
    default:
        return a >= b;
    }
}

static bool M_CompareFloats(const int16_t opcode, const float a, const float b)
{
    switch (opcode) {
    case ECL_OP_JUMP_EQUAL_FLOAT:
        return a == b;
    case ECL_OP_JUMP_NOT_EQUAL_FLOAT:
        return a != b;
    case ECL_OP_JUMP_LESS_FLOAT:
        return a < b;
    case ECL_OP_JUMP_LESS_EQUAL_FLOAT:
        return a <= b;
    case ECL_OP_JUMP_GREATER_FLOAT:
        return a > b;
    default:
        return a >= b;
    }
}

// Jumps to the target of instr at time.
static ECL_STEP M_JumpAt(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t time,
    int32_t *const pc)
{
    enemy->script.state.timer.current = time;
    *pc = instr->target;
    return ECL_STEP_JUMP;
}

static void M_Move(ENEMY *const enemy)
{
    switch (enemy->flags.move) {
    case ENEMY_MOVE_CIRCLE: {
        enemy->move.circle.angle = Angle_AddNormalize(
            enemy->move.circle.angle,
            GameTime_GetSpeed() * enemy->move.circle.angular_velocity);
        enemy->move.circle.radius =
            GameTime_GetSpeed() * enemy->move.circle.radius_velocity
            + enemy->move.circle.radius;
        float x;
        float y;
        X87_SinCosScale(
            enemy->move.circle.angle, enemy->move.circle.radius, &x, &y);
        enemy->move.velocity.x = x + enemy->move.start.x - enemy->move.pos.x;
        enemy->move.velocity.y = y + enemy->move.start.y - enemy->move.pos.y;
        enemy->move.angle =
            X87_Atan2(enemy->move.velocity.y, enemy->move.velocity.x);
        break;
    }
    case ENEMY_MOVE_ANGLE:
        enemy->move.angle = Angle_AddNormalize(
            enemy->move.angle,
            GameTime_GetSpeed() * enemy->move.angular_velocity);
        enemy->move.speed =
            GameTime_GetSpeed() * enemy->move.acceleration + enemy->move.speed;
        X87_SinCosScale(
            enemy->move.angle, enemy->move.speed, &enemy->move.velocity.x,
            &enemy->move.velocity.y);
        enemy->move.velocity.z = 0.0f;
        break;
    case ENEMY_MOVE_TO: {
        Timer_SubAt(&enemy->move.timer, 1, GameTime_GetSpeed());
        float t = 1.0f
            - Timer_GetFloat(&enemy->move.timer) / (float)enemy->move.duration;
        if (t < 0.0f) {
            t = 0.0f;
        }
        t = EnemyEcl_ApplyEase(enemy->flags.ease, t);
        enemy->move.velocity = Vec3_Sub(
            Vec3_Add(Vec3_Scale(enemy->move.delta, t), enemy->move.start),
            enemy->move.pos);
        if (enemy->flags.mirrored) {
            enemy->move.velocity.x = -enemy->move.velocity.x;
        }
        enemy->move.angle =
            X87_Atan2(enemy->move.velocity.y, enemy->move.velocity.x);
        if (enemy->move.timer.current <= 0) {
            enemy->flags.move = ENEMY_MOVE_VELOCITY;
            enemy->move.pos = Vec3_Add(enemy->move.start, enemy->move.delta);
            enemy->move.velocity = (VEC3) {};
        }
        return;
    }
    default:
        return;
    }
    if (enemy->move.duration > 0) {
        Timer_SubAt(&enemy->move.timer, 1, GameTime_GetSpeed());
        if (enemy->move.timer.current <= 0) {
            enemy->flags.move = ENEMY_MOVE_VELOCITY;
        }
    }
}

static void M_Turn(ENEMY *const enemy)
{
    uint8_t facing = ENEMY_FACING_STILL;
    if (enemy->move.velocity.x < -M_TURN_SPEED) {
        facing = enemy->flags.mirrored ? ENEMY_FACING_RIGHT : ENEMY_FACING_LEFT;
    } else if (enemy->move.velocity.x > M_TURN_SPEED) {
        facing = enemy->flags.mirrored ? ENEMY_FACING_LEFT : ENEMY_FACING_RIGHT;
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

static void M_UpdateHiddenByBomb(ENEMY *const enemy)
{
    if (!enemy->flags.boss || g_Session->run.stage < M_STAGE_EXTRA) {
        return;
    }
    if (Player_IsBombing() && g_EnemyPool->spell_card.state != ENEMY_SPELL_NONE
        && g_EnemyPool->spell_card.index >= M_HIDDEN_SPELL_CARDS) {
        enemy->flags.hidden_by_bomb = true;
        enemy->bomb_hide_frames = 1;
    } else if (enemy->bomb_hide_frames > 0) {
        enemy->bomb_hide_frames--;
    } else {
        enemy->flags.hidden_by_bomb = false;
    }
}

ECL_STEP EnemyEcl_Nop(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Delete(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    return ECL_STEP_DELETE;
}

ECL_STEP EnemyEcl_Wait(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    Timer_Set(&state->wait, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Loop(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The count of a constant operand lives in the instruction.
    const int32_t count = *EnemyEcl_GetIntVar(enemy, instr, 2);
    EnemyEcl_SetIntArg(enemy, instr, 2, EnemyEcl_WrapInt((int64_t)count - 1));
    if (EnemyEcl_GetIntArg(enemy, instr, 2) <= 0) {
        return ECL_STEP_NEXT;
    }
    return M_JumpAt(enemy, instr, instr->args[0].i, pc);
}

ECL_STEP EnemyEcl_Jump(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    return M_JumpAt(enemy, instr, instr->args[0].i, pc);
}

ECL_STEP EnemyEcl_JumpIfInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t a = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t b = EnemyEcl_GetIntArg(enemy, instr, 1);
    if (!M_CompareInts(instr->opcode, a, b)) {
        return ECL_STEP_NEXT;
    }
    return M_JumpAt(enemy, instr, instr->args[2].i, pc);
}

ECL_STEP EnemyEcl_JumpIfFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float a = EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float b = EnemyEcl_GetFloatArg(enemy, instr, 1);
    if (!M_CompareFloats(instr->opcode, a, b)) {
        return ECL_STEP_NEXT;
    }
    return M_JumpAt(enemy, instr, instr->args[2].i, pc);
}

ECL_STEP EnemyEcl_CallSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_Call(enemy, *pc + 1, (int16_t)instr->args[0].i);
    return ECL_STEP_RESTART;
}

// Returns from a call or an interrupt. The depth goes down also without a
// call stack.
ECL_STEP EnemyEcl_Return(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    enemy->script.depth--;
    if (state->in_timed_call) {
        enemy->script.periodic.vars = state->vars;
        state->in_timed_call = false;
    }
    *state = *M_StackSlot(enemy, enemy->script.depth);
    return ECL_STEP_RESTART;
}

ECL_STEP EnemyEcl_InterruptSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.pending_interrupt = EnemyEcl_GetIntArg(enemy, instr, 0);
    M_Interrupt(enemy, *pc + 1);
    return ECL_STEP_RESTART;
}

ECL_STEP EnemyEcl_AddTime(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    Timer_AddAt(
        &state->timer, EnemyEcl_GetIntArg(enemy, instr, 0),
        GameTime_GetSpeed());
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_CallFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t func = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(func >= 0 && func < ECL_FUNC_COUNT);
    g_EnemyEclPatterns[func].run(enemy, instr->args[1].i);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetFrameFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) >= 0) {
        const int32_t func = EnemyEcl_GetIntArg(enemy, instr, 0);
        ASSERT(func < ECL_FUNC_COUNT);
        enemy->script.state.frame_func = (ECL_FUNC)func;
        enemy->script.state.frame_func_arg = instr->args[1].i;
    } else {
        enemy->script.state.frame_func = ECL_FUNC_NONE;
    }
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
    Timer_Set(&state->wait, 0);
    state->sub = sub;
}

ECL_RUN EnemyEcl_RunEnemy(ENEMY *const enemy)
{
    ECL_STATE *const state = &enemy->script.state;
    const uint32_t difficulty = 1u
        << ((uint32_t)g_Session->run.difficulty & 31);
    int32_t pc;
restart:
    pc = state->pc;
    if (enemy->script.pending_interrupt >= 0) {
        // The saved state resumes after the instruction due next, so a
        // pending interrupt skips it.
        M_Interrupt(enemy, pc + 1);
        goto restart;
    }
    if (M_StartPeriodic(enemy)) {
        pc = state->pc;
    }
    while (true) {
        if (state->wait.current > 0) {
            Timer_SubAt(&state->wait, 1, GameTime_GetSpeed());
            Timer_SubAt(&state->timer, 1, GameTime_GetSpeed());
            break;
        }
        ECL_INSTR *const instr = EnemyEcl_GetInstr(state->sub, pc);
        if (state->timer.current != instr->time) {
            break;
        }
        ASSERT(instr->time != -1);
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
            Timer_TickAt(&enemy->shots.timer, GameTime_GetSpeed());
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
            g_EnemyEclPatterns[state->frame_func].run(
                enemy, state->frame_func_arg);
        }
        EnemyEcl_RunInterps(enemy);
    }
    state->pc = pc;
    Timer_TickAt(&state->timer, GameTime_GetSpeed());
    EnemyEcl_UpdateSpellCardBonus(enemy);
    M_UpdateHiddenByBomb(enemy);
    return ECL_RUN_CONTINUE;
}
