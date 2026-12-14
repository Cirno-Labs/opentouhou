#include "th09/enemy/ecl/vm.h"

#include "th09/anm.h"
#include "th09/enemy/ecl/vars.h"
#include "th09/enemy/pool.h"
#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

#define M_MAX_DEPTH 15
#define M_TURN_SPEED 0.01f

// Runs instr, the instruction at *pc of enemy. Sets *pc to the target of
// a jump.
typedef ECL_STEP (*M_HANDLER)(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);

// Tells how a context ended its frame.
typedef enum {
    M_CONTEXT_DONE,
    M_CONTEXT_DELETE,
    M_CONTEXT_ENDED, // a thread ended by its return
} M_CONTEXT;

// Saves the running context to resume at next and starts the pending
// interrupt in the main context, which the running call stack keeps. The
// interrupt's subroutine is enemy.ecl's, whichever file the context runs.
static void M_Interrupt(ENEMY *const enemy, const int32_t next)
{
    enemy->script.current->pc = next;
    if (!enemy->flags.no_call_stack) {
        enemy->script.current_stack[enemy->script.depth] = enemy->script.state;
    }
    const int32_t index = enemy->script.pending_interrupt;
    ASSERT(index >= 0 && index < ENEMY_INTERRUPT_COUNT);
    EnemyEcl_StartSub(
        &enemy->script.state, ECL_FILE_ENEMY, enemy->script.interrupts[index]);
    if (enemy->script.depth < M_MAX_DEPTH) {
        enemy->script.depth++;
    }
    enemy->script.pending_interrupt = -1;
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
    ECL_STATE *const state = enemy->script.current;
    Timer_Set(&state->timer, time);
    state->jumped = false;
    *pc = instr->target;
    return ECL_STEP_JUMP;
}

// Jumps as M_JumpAt does, but only until the timer's next step, which goes
// on from the count before the jump.
static ECL_STEP M_JumpIfAt(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t time,
    int32_t *const pc)
{
    ECL_STATE *const state = enemy->script.current;
    if (!state->jumped) {
        state->unjumped_time = state->timer.current;
        state->jumped = true;
    }
    state->timer.current = time;
    *pc = instr->target;
    return ECL_STEP_JUMP;
}

// Takes the count back from a conditional jump before the timer steps.
static void M_Unjump(ECL_STATE *const state)
{
    if (state->jumped) {
        state->timer.current = state->unjumped_time;
        state->jumped = false;
    }
}

static void M_RunPattern(
    ENEMY *const enemy, const int32_t func, const ECL_INSTR *const instr)
{
    ASSERT(func >= 0 && func < ECL_FUNC_COUNT);
    g_EnemyEclPatterns[func].run(enemy, instr);
}

// Counts down the duration of a move by angle or around a circle.
static void M_CountDownMove(ENEMY *const enemy)
{
    if (enemy->move.duration > 0) {
        Timer_SubAt(&enemy->move.timer, 1, GameTime_GetSpeed());
        if (enemy->move.timer.current <= 0) {
            enemy->flags.move = ENEMY_MOVE_VELOCITY;
        }
    }
}

static void M_MoveTo(ENEMY *const enemy)
{
    Timer_SubAt(&enemy->move.timer, 1, GameTime_GetSpeed());
    float t =
        1.0f - Timer_GetFloat(&enemy->move.timer) / (float)enemy->move.duration;
    if (t < 0.0f) {
        t = 0.0f;
    }
    t = EnemyEcl_ApplyEase(enemy->flags.ease, t);
    enemy->move.velocity = Vec3_Sub(
        Vec3_Add(enemy->move.start, Vec3_Scale(enemy->move.delta, t)),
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
}

// Moves a bursting enemy as its side's character holds it: it drifts
// sideways at random and rises, faster until 120 frames, by hold_rise. A
// hold_rise of 0 stops it instead.
static void M_MoveHeld(ENEMY *const enemy, const float rise)
{
    VEC3 *const velocity = &enemy->move.velocity2;
    *velocity = (VEC3) {};
    if (rise != 0.0f) {
        const float step = -rise / 120.0f;
        velocity->x = Random_F32SignedInRange(0.1f);
        velocity->y = enemy->burst_timer.current > 120
            ? -rise
            : Timer_GetFloat(&enemy->burst_timer) * step;
    }
    Timer_TickAt(&enemy->burst_timer, GameTime_GetSpeed());
}

// A spirit that the player's focus area catches bursts: it starts its
// burst script and stops turning. Its side's character then holds it.
static void M_Hold(ENEMY *const enemy)
{
    if (enemy->flags.spirit == 0) {
        return;
    }
    const SIDE_ID side = enemy->side;
    const PLAYER *const player = &g_Players[side];
    const PLAYER_CHARACTER *const character = player->character;
    if (!enemy->flags.bursting && player->effects.focus != nullptr
        && character->is_near != nullptr
        && character->is_near(side, enemy->move.pos)) {
        enemy->flags.bursting = true;
        const int32_t script = enemy->flags.spirit + 0x16;
        Anm_StartScript(&enemy->vm, EnemyEcl_GetScript(enemy, script));
        enemy->turns.left = -1;
        const int32_t pan = side == SIDE_P1 ? -SOUND_SIDE_PAN : SOUND_SIDE_PAN;
        Sound_PlayEffectPanned(SOUND_EFFECT_GO_SPELL, pan);
    }
    if (enemy->flags.bursting) {
        M_MoveHeld(enemy, character->hold_rise);
    }
}

static void M_Move(ENEMY *const enemy)
{
    switch (enemy->flags.move) {
    case ENEMY_MOVE_CIRCLE: {
        enemy->move.circle.angle = Angle_AddNormalize(
            enemy->move.circle.angle,
            GameTime_GetSpeed() * enemy->move.circle.angular_velocity);
        enemy->move.circle.radius = g_Session->run.timeline_speed
                * enemy->move.circle.radius_velocity * GameTime_GetSpeed()
            + enemy->move.circle.radius;
        float x = 0.0f;
        float y = 0.0f;
        X87_SinCosScale(
            enemy->move.circle.angle, enemy->move.circle.radius, &x, &y);
        enemy->move.velocity.x = x + enemy->move.start.x - enemy->move.pos.x;
        enemy->move.velocity.y = y + enemy->move.start.y - enemy->move.pos.y;
        enemy->move.angle =
            X87_Atan2(enemy->move.velocity.y, enemy->move.velocity.x);
        M_CountDownMove(enemy);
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
        M_CountDownMove(enemy);
        break;
    case ENEMY_MOVE_TO:
        M_MoveTo(enemy);
        break;
    default:
        break;
    }
    M_Hold(enemy);
}

static void M_Turn(ENEMY *const enemy)
{
    float velocity = enemy->move.velocity.x;
    if (enemy->flags.mirrored) {
        velocity = -velocity;
    }
    uint8_t facing = ENEMY_FACING_STILL;
    if (velocity < -M_TURN_SPEED) {
        facing = ENEMY_FACING_LEFT;
    } else if (velocity > M_TURN_SPEED) {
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
    Anm_StartScript(&enemy->vm, EnemyEcl_GetScript(enemy, script));
    enemy->flags.facing = facing;
}

static void M_Shoot(ENEMY *const enemy)
{
    if (enemy->shots.interval > 0) {
        Timer_TickAt(&enemy->shots.timer, GameTime_GetSpeed());
        if (enemy->shots.timer.current >= enemy->shots.interval) {
            EnemyEcl_FireShot(enemy, &enemy->shots.fire_instr);
            Timer_Set(&enemy->shots.timer, 0);
        }
    }
    if (enemy->turns.left >= 0) {
        M_Turn(enemy);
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
    Timer_Set(
        &enemy->script.current->wait, EnemyEcl_GetIntArg(enemy, instr, 0));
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
    return M_JumpIfAt(enemy, instr, instr->args[2].i, pc);
}

ECL_STEP EnemyEcl_JumpIfFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float a = EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float b = EnemyEcl_GetFloatArg(enemy, instr, 1);
    if (!M_CompareFloats(instr->opcode, a, b)) {
        return ECL_STEP_NEXT;
    }
    return M_JumpIfAt(enemy, instr, instr->args[2].i, pc);
}

ECL_STEP EnemyEcl_CallSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_Call(enemy, *pc + 1, (int16_t)instr->args[0].i);
    return ECL_STEP_RESTART;
}

// Returns from a call. Below the bottom of the stack, frees the running
// thread and goes back to the main context.
ECL_STEP EnemyEcl_Return(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.depth--;
    if (enemy->script.depth >= 0) {
        *enemy->script.current =
            enemy->script.current_stack[enemy->script.depth];
        return ECL_STEP_RESTART;
    }
    const int32_t index = enemy->script.current->thread - 1;
    ASSERT(index >= 0 && index < ECL_THREAD_COUNT);
    Mem_Free(enemy->script.threads[index]);
    enemy->script.threads[index] = nullptr;
    enemy->script.current_stack = enemy->script.stack;
    enemy->script.current = &enemy->script.state;
    enemy->script.depth = enemy->script.saved_depth;
    return ECL_STEP_END_THREAD;
}

ECL_STEP EnemyEcl_InterruptSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->script.pending_interrupt =
        (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    M_Interrupt(enemy, *pc + 1);
    return ECL_STEP_RESTART;
}

// Starts subroutine word 1 of enemy.ecl in thread word 0 with the
// variables of the running context, or only frees the thread for a
// negative subroutine.
ECL_STEP EnemyEcl_StartThread(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ECL_THREAD_COUNT);
    ENEMY_THREAD *const old = enemy->script.threads[index];
    // The original would go on running the freed thread.
    ASSERT(old == nullptr || enemy->script.current != &old->state);
    Mem_Free(old);
    enemy->script.threads[index] = nullptr;
    if (EnemyEcl_GetIntArg(enemy, instr, 1) < 0) {
        return ECL_STEP_NEXT;
    }
    ENEMY_THREAD *const thread = Mem_AllocZ(sizeof(*thread));
    thread->sub = EnemyEcl_GetIntArg(enemy, instr, 1);
    thread->state.frame_func = ECL_FUNC_NONE;
    EnemyEcl_StartSub(&thread->state, ECL_FILE_ENEMY, (int16_t)thread->sub);
    thread->state.vars = enemy->script.current->vars;
    enemy->script.threads[index] = thread;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AddTime(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_Unjump(enemy->script.current);
    Timer_AddAt(
        &enemy->script.current->timer, EnemyEcl_GetIntArg(enemy, instr, 0),
        GameTime_GetSpeed());
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_CallFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_RunPattern(enemy, EnemyEcl_GetIntArg(enemy, instr, 0), instr);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetFrameFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = enemy->script.current;
    if (EnemyEcl_GetIntArg(enemy, instr, 0) < 0) {
        state->frame_func = ECL_FUNC_NONE;
        return ECL_STEP_NEXT;
    }
    const int32_t func = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(func < ECL_FUNC_COUNT);
    state->frame_func = (ECL_FUNC)func;
    state->frame_func_instr = instr;
    return ECL_STEP_NEXT;
}

static const M_HANDLER m_Handlers[ECL_OP_COUNT] = {
#define M_ENTRY(name, value, handler) [ECL_OP_##name] = EnemyEcl_##handler,
    ECL_OPS(M_ENTRY)
#undef M_ENTRY
};

// Runs the instructions of the running context that are due this frame.
// A thread starts its frame without starting the pending interrupt; a
// call or a return in it starts it.
static M_CONTEXT M_RunContext(ENEMY *const enemy, bool interruptible)
{
    int32_t pc;
restart:
    pc = enemy->script.current->pc;
    if (interruptible && enemy->script.pending_interrupt >= 0) {
        // The saved context resumes after the instruction due next, so a
        // pending interrupt skips it.
        M_Interrupt(enemy, pc + 1);
        goto restart;
    }
    ECL_STATE *const state = enemy->script.current;
    while (true) {
        enemy->move.abs_pos = Vec3_Add(enemy->move.pos, enemy->move.origin);
        if (state->wait.current > 0) {
            Timer_SubAt(&state->wait, 1, GameTime_GetSpeed());
            M_Unjump(state);
            Timer_SubAt(&state->timer, 1, GameTime_GetSpeed());
            break;
        }
        ECL_INSTR *const instr =
            EnemyEcl_GetInstr(enemy->side, state->file, state->sub, pc);
        if (state->timer.current != instr->time) {
            break;
        }
        ASSERT(instr->time != -1);
        const uint8_t mask =
            ECL_DIFFICULTY_MASK | enemy->script.difficulty_mask_extra;
        if ((instr->difficulty_mask & mask) != mask) {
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
            interruptible = true;
            goto restart;
        case ECL_STEP_DELETE:
            return M_CONTEXT_DELETE;
        case ECL_STEP_END_THREAD:
            return M_CONTEXT_ENDED;
        }
    }
    state->pc = pc;
    return M_CONTEXT_DONE;
}

// Ends the frame of the running context: its frame function and its
// curves while the enemy has life, the depth it keeps and its time. A
// curve that moves the enemy turns the move into a velocity, which also
// takes back what the frame function moved.
static void M_FinishContext(ENEMY *const enemy, const int32_t thread)
{
    ECL_STATE *const state = enemy->script.current;
    if (enemy->life > 0) {
        const VEC3 saved = enemy->move.pos;
        if (state->frame_func != ECL_FUNC_NONE) {
            M_RunPattern(enemy, state->frame_func, state->frame_func_instr);
        }
        if (EnemyEcl_RunInterps(enemy)) {
            enemy->move.velocity.x = enemy->move.pos.x - saved.x;
            enemy->move.velocity.y = enemy->move.pos.y - saved.y;
            enemy->move.angle =
                X87_Atan2(enemy->move.velocity.y, enemy->move.velocity.x);
            enemy->move.pos = saved;
        }
    }
    if (thread < 0) {
        enemy->script.saved_depth = enemy->script.depth;
    } else {
        enemy->script.threads[thread]->depth = enemy->script.depth;
    }
    // session: timeline_speed stays 1, which the original adds.
    M_Unjump(state);
    Timer_AddAt(&state->timer, 1, GameTime_GetSpeed());
}

// Makes the first thread after thread the running context. Returns its
// index, or ECL_THREAD_COUNT when none is left.
static int32_t M_NextThread(ENEMY *const enemy, const int32_t thread)
{
    for (int32_t i = thread + 1; i < ECL_THREAD_COUNT; i++) {
        ENEMY_THREAD *const next = enemy->script.threads[i];
        if (next != nullptr) {
            enemy->script.current_stack = next->stack;
            enemy->script.current = &next->state;
            next->state.thread = i + 1;
            enemy->script.depth = next->depth;
            return i;
        }
    }
    return ECL_THREAD_COUNT;
}

void EnemyEcl_StartSub(
    ECL_STATE *const state, const ECL_FILE file, const int16_t sub)
{
    if (sub < 0) {
        return;
    }
    state->pc = 0;
    Timer_Set(&state->timer, 0);
    state->jumped = false;
    Timer_Set(&state->wait, 0);
    state->sub = sub;
    state->file = file;
}

ECL_RUN EnemyEcl_RunEnemy(ENEMY *const enemy)
{
    enemy->script.current_stack = enemy->script.stack;
    enemy->script.current = &enemy->script.state;
    enemy->script.depth = enemy->script.saved_depth;
    for (int32_t thread = -1; thread < ECL_THREAD_COUNT;
         thread = M_NextThread(enemy, thread)) {
        switch (M_RunContext(enemy, thread < 0)) {
        case M_CONTEXT_DONE:
            M_FinishContext(enemy, thread);
            break;
        case M_CONTEXT_DELETE:
            return ECL_RUN_DELETE;
        case M_CONTEXT_ENDED:
            break;
        }
    }
    enemy->script.current_stack = enemy->script.stack;
    enemy->script.current = &enemy->script.state;
    M_Move(enemy);
    if (enemy->life > 0) {
        M_Shoot(enemy);
    }
    return ECL_RUN_CONTINUE;
}

void EnemyEcl_Call(ENEMY *const enemy, const int32_t next, const int16_t sub)
{
    ECL_STATE *const state = enemy->script.current;
    state->pc = next;
    if (!enemy->flags.no_call_stack) {
        enemy->script.current_stack[enemy->script.depth] = *state;
    }
    EnemyEcl_StartSub(state, state->file, sub);
    EnemyEcl_CopyCallArgs(enemy->side, state->file, &state->vars);
    if (!enemy->flags.no_call_stack && enemy->script.depth < M_MAX_DEPTH) {
        enemy->script.depth++;
    }
}
