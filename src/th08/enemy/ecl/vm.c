#include "th08/enemy/ecl/vm.h"

#include "th08/anm.h"
#include "th08/enemy/ecl/vars.h"
#include "th08/enemy/pool.h"
#include "th08/game_time.h"
#include "th08/session.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#define M_MAX_DEPTH 15
#define M_TURN_SPEED 0.01f
#define M_DIFFICULTY_EXTRA 4
#define M_EXTRA_MASK 0xf

// Runs instr, the instruction at *pc of enemy. Sets *pc to the target of
// a jump.
typedef ECL_STEP (*M_HANDLER)(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);

// Tells how a context ended its frame.
typedef enum {
    M_CONTEXT_DONE,
    M_CONTEXT_DELETE,
    M_CONTEXT_ENDED, // a thread ended by its return
} M_CONTEXT;

static uint8_t M_DifficultyMask(void)
{
    const int32_t difficulty = g_Session->run.difficulty;
    if (difficulty >= M_DIFFICULTY_EXTRA) {
        return M_EXTRA_MASK;
    }
    return (uint8_t)(1 << difficulty);
}

// Saves the running context to resume at next and starts the pending
// interrupt in the main context, which the running call stack keeps.
static void M_Interrupt(ENEMY *const enemy, const int32_t next)
{
    enemy->script.current->pc = next;
    if (!enemy->flags.no_call_stack) {
        enemy->script.current_stack[enemy->script.depth] = enemy->script.state;
    }
    const int32_t index = enemy->script.pending_interrupt;
    ASSERT(index >= 0 && index < ENEMY_INTERRUPT_COUNT);
    EnemyEcl_StartSub(&enemy->script.state, enemy->script.interrupts[index]);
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
    enemy->script.current->timer.current = time;
    *pc = instr->target;
    return ECL_STEP_JUMP;
}

static void M_RunPattern(
    ENEMY *const enemy, const int32_t func, const ECL_INSTR *const instr)
{
    ASSERT(func >= 0 && func < ECL_FUNC_COUNT);
    const ECL_PATTERN *const pattern = &g_EnemyEclPatterns[func];
    if (pattern->run == nullptr) {
        LOG_FATAL("pattern function %d is not ported", func);
    }
    pattern->run(enemy, instr);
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
    int32_t first = ENEMY_FIRST_SCRIPT;
    if (enemy->flags.use_stage_anm) {
        first = ENEMY_STAGE_FIRST_SCRIPT;
    }
    Anm_StartScript(&enemy->vm, script + first);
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

// Starts subroutine word 1 in thread word 0 with the variables of the
// running context, or only frees the thread for a negative subroutine.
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
    EnemyEcl_StartSub(&thread->state, (int16_t)thread->sub);
    thread->state.vars = enemy->script.current->vars;
    enemy->script.threads[index] = thread;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AddTime(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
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

// Holds the handlers ported so far; an opcode without one fails the run.
static const M_HANDLER m_Handlers[ECL_OP_COUNT] = {
    [ECL_OP_NOP] = EnemyEcl_Nop,
    [ECL_OP_DELETE] = EnemyEcl_Delete,
    [ECL_OP_WAIT] = EnemyEcl_Wait,
    [ECL_OP_NOP_3] = EnemyEcl_Nop,
    [ECL_OP_JUMP] = EnemyEcl_Jump,
    [ECL_OP_LOOP] = EnemyEcl_Loop,
    [ECL_OP_SET_INT] = EnemyEcl_SetInt,
    [ECL_OP_SET_FLOAT] = EnemyEcl_SetFloat,
    [ECL_OP_RANDOM_SIGN_INT] = EnemyEcl_RandomSignInt,
    [ECL_OP_RANDOM_SIGN_FLOAT] = EnemyEcl_RandomSignFloat,
    [ECL_OP_ADD_ASSIGN_INT] = EnemyEcl_ArithAssignInt,
    [ECL_OP_SUB_ASSIGN_INT] = EnemyEcl_ArithAssignInt,
    [ECL_OP_MUL_ASSIGN_INT] = EnemyEcl_ArithAssignInt,
    [ECL_OP_DIV_ASSIGN_INT] = EnemyEcl_ArithAssignInt,
    [ECL_OP_MOD_ASSIGN_INT] = EnemyEcl_ArithAssignInt,
    [ECL_OP_ADD_ASSIGN_FLOAT] = EnemyEcl_ArithAssignFloat,
    [ECL_OP_SUB_ASSIGN_FLOAT] = EnemyEcl_ArithAssignFloat,
    [ECL_OP_MUL_ASSIGN_FLOAT] = EnemyEcl_ArithAssignFloat,
    [ECL_OP_DIV_ASSIGN_FLOAT] = EnemyEcl_ArithAssignFloat,
    [ECL_OP_MOD_ASSIGN_FLOAT] = EnemyEcl_ArithAssignFloat,
    [ECL_OP_ADD_INT] = EnemyEcl_ArithInt,
    [ECL_OP_SUB_INT] = EnemyEcl_ArithInt,
    [ECL_OP_MUL_INT] = EnemyEcl_ArithInt,
    [ECL_OP_DIV_INT] = EnemyEcl_ArithInt,
    [ECL_OP_MOD_INT] = EnemyEcl_ArithInt,
    [ECL_OP_ADD_FLOAT] = EnemyEcl_ArithFloat,
    [ECL_OP_SUB_FLOAT] = EnemyEcl_ArithFloat,
    [ECL_OP_MUL_FLOAT] = EnemyEcl_ArithFloat,
    [ECL_OP_DIV_FLOAT] = EnemyEcl_ArithFloat,
    [ECL_OP_MOD_FLOAT] = EnemyEcl_ArithFloat,
    [ECL_OP_INCREMENT] = EnemyEcl_Increment,
    [ECL_OP_DECREMENT] = EnemyEcl_Increment,
    [ECL_OP_SIN] = EnemyEcl_Sin,
    [ECL_OP_COS] = EnemyEcl_Cos,
    [ECL_OP_ANGLE] = EnemyEcl_Angle,
    [ECL_OP_LERP] = EnemyEcl_Lerp,
    [ECL_OP_INTERPOLATE] = EnemyEcl_SetInterp,
    [ECL_OP_NORMALIZE_ANGLE] = EnemyEcl_NormalizeAngle,
    [ECL_OP_POLAR_NORMALIZED] = EnemyEcl_PolarNormalized,
    [ECL_OP_DISTANCE] = EnemyEcl_Distance,
    [ECL_OP_JUMP_EQUAL_INT] = EnemyEcl_JumpIfInt,
    [ECL_OP_JUMP_EQUAL_FLOAT] = EnemyEcl_JumpIfFloat,
    [ECL_OP_JUMP_NOT_EQUAL_INT] = EnemyEcl_JumpIfInt,
    [ECL_OP_JUMP_NOT_EQUAL_FLOAT] = EnemyEcl_JumpIfFloat,
    [ECL_OP_JUMP_LESS_INT] = EnemyEcl_JumpIfInt,
    [ECL_OP_JUMP_LESS_FLOAT] = EnemyEcl_JumpIfFloat,
    [ECL_OP_JUMP_LESS_EQUAL_INT] = EnemyEcl_JumpIfInt,
    [ECL_OP_JUMP_LESS_EQUAL_FLOAT] = EnemyEcl_JumpIfFloat,
    [ECL_OP_JUMP_GREATER_INT] = EnemyEcl_JumpIfInt,
    [ECL_OP_JUMP_GREATER_FLOAT] = EnemyEcl_JumpIfFloat,
    [ECL_OP_JUMP_GREATER_EQUAL_INT] = EnemyEcl_JumpIfInt,
    [ECL_OP_JUMP_GREATER_EQUAL_FLOAT] = EnemyEcl_JumpIfFloat,
    [ECL_OP_CALL] = EnemyEcl_CallSub,
    [ECL_OP_RETURN] = EnemyEcl_Return,
    [ECL_OP_SET_POS] = EnemyEcl_SetPos,
    [ECL_OP_MOVE_TO] = EnemyEcl_MoveTo,
    [ECL_OP_SET_MOTION] = EnemyEcl_SetMotion,
    [ECL_OP_MOVE_ANGLE] = EnemyEcl_MoveAngle,
    [ECL_OP_RANDOM_ANGLE_IN_BOUNDS] = EnemyEcl_RandomAngleInBounds,
    [ECL_OP_AIM_AT_PLAYER] = EnemyEcl_AimAtPlayer,
    [ECL_OP_MOVE_AT_PLAYER] = EnemyEcl_MoveAtPlayer,
    [ECL_OP_SET_ANGULAR_VELOCITY] = EnemyEcl_SetAngularVelocity,
    [ECL_OP_SET_ACCELERATION] = EnemyEcl_SetAcceleration,
    [ECL_OP_MOVE_CIRCLE] = EnemyEcl_MoveCircle,
    [ECL_OP_MOVE_CIRCLE_HERE] = EnemyEcl_MoveCircleHere,
    [ECL_OP_TIME_CIRCLE_MOVE] = EnemyEcl_TimeCircleMove,
    [ECL_OP_SET_BOUNDS] = EnemyEcl_SetBounds,
    [ECL_OP_CLEAR_BOUNDS] = EnemyEcl_ClearBounds,
    [ECL_OP_FIRE_FAN_AT_PLAYER] = EnemyEcl_Fire,
    [ECL_OP_FIRE_FAN] = EnemyEcl_Fire,
    [ECL_OP_FIRE_RING_AT_PLAYER] = EnemyEcl_Fire,
    [ECL_OP_FIRE_RING] = EnemyEcl_Fire,
    [ECL_OP_FIRE_RING_OFFSET_AT_PLAYER] = EnemyEcl_Fire,
    [ECL_OP_FIRE_RING_OFFSET] = EnemyEcl_Fire,
    [ECL_OP_FIRE_RANDOM_ANGLE] = EnemyEcl_Fire,
    [ECL_OP_FIRE_RING_RANDOM_SPEED] = EnemyEcl_Fire,
    [ECL_OP_FIRE_RANDOM] = EnemyEcl_Fire,
    [ECL_OP_SET_INTERVAL] = EnemyEcl_SetInterval,
    [ECL_OP_SET_INTERVAL_RANDOM] = EnemyEcl_SetInterval,
    [ECL_OP_HOLD_FIRE] = EnemyEcl_HoldFire,
    [ECL_OP_RELEASE_FIRE] = EnemyEcl_ReleaseFire,
    [ECL_OP_FIRE_AGAIN] = EnemyEcl_FireAgain,
    [ECL_OP_SET_SHOT_OFFSET] = EnemyEcl_SetShotOffset,
    [ECL_OP_SET_SHOT_COMMAND] = EnemyEcl_SetShotCommand,
    [ECL_OP_CLEAR_BULLETS] = EnemyEcl_ClearBullets,
    [ECL_OP_SET_SHOT_SOUND] = EnemyEcl_SetShotSound,
    [ECL_OP_LASER] = EnemyEcl_SpawnLaser,
    [ECL_OP_LASER_AT_PLAYER] = EnemyEcl_SpawnLaser,
    [ECL_OP_SET_LASER_INDEX] = EnemyEcl_SetLaserIndex,
    [ECL_OP_TURN_LASER] = EnemyEcl_TurnLaser,
    [ECL_OP_AIM_LASER] = EnemyEcl_AimLaser,
    [ECL_OP_MOVE_LASER] = EnemyEcl_MoveLaser,
    [ECL_OP_TEST_LASER] = EnemyEcl_TestLaser,
    [ECL_OP_END_LASER] = EnemyEcl_EndLaser,
    [ECL_OP_SET_RANK_GROWTH] = EnemyEcl_SetRankGrowth,
    [ECL_OP_FORGET_LASERS] = EnemyEcl_ForgetLasers,
    [ECL_OP_CLEAR_BULLETS_IN_CIRCLE] = EnemyEcl_ClearBulletsInCircle,
    [ECL_OP_DELETE_BULLETS] = EnemyEcl_DeleteBullets,
    [ECL_OP_SET_LASER_ANGLE] = EnemyEcl_SetLaserAngle,
    [ECL_OP_HIDE_LASER_ORIGIN] = EnemyEcl_HideLaserOrigin,
    [ECL_OP_SET_LASER_LENGTH] = EnemyEcl_SetLaserLength,
    [ECL_OP_SET_LASER_OFFSETS] = EnemyEcl_SetLaserOffsets,
    [ECL_OP_SET_MIN_SHOT_DISTANCE] = EnemyEcl_SetMinShotDistance,
    [ECL_OP_SET_HITBOX] = EnemyEcl_SetHitbox,
    [ECL_OP_SET_EXTRA_HITBOX] = EnemyEcl_SetExtraHitbox,
    [ECL_OP_SET_FLAGS] = EnemyEcl_SetFlags,
    [ECL_OP_ADD_FLAGS] = EnemyEcl_AddFlags,
    [ECL_OP_REMOVE_FLAGS] = EnemyEcl_RemoveFlags,
    [ECL_OP_SET_EMITS_EFFECT] = EnemyEcl_SetEmitsEffect,
    [ECL_OP_CALL_BOSS] = EnemyEcl_CallBoss,
    [ECL_OP_INTERRUPT_BOSS] = EnemyEcl_InterruptBoss,
    [ECL_OP_START_SPELL_CARD] = EnemyEcl_StartSpellCard,
    [ECL_OP_END_SPELL_CARD] = EnemyEcl_EndSpellCard,
    [ECL_OP_SET_INTERRUPT] = EnemyEcl_SetInterrupt,
    [ECL_OP_SET_BOSS] = EnemyEcl_SetBoss,
    [ECL_OP_SET_DEATH] = EnemyEcl_SetDeath,
    [ECL_OP_SET_DEATH_SUB] = EnemyEcl_SetDeathSub,
    [ECL_OP_SET_LIFE] = EnemyEcl_SetLife,
    [ECL_OP_SET_CALLBACK_TIMER] = EnemyEcl_SetCallbackTimer,
    [ECL_OP_SET_LIFE_CALLBACK] = EnemyEcl_SetLifeCallback,
    [ECL_OP_SET_TIME_CALLBACK] = EnemyEcl_SetTimeCallback,
    [ECL_OP_SET_DEATH_EFFECTS] = EnemyEcl_SetDeathEffects,
    [ECL_OP_SET_ROTATE_SPRITE] = EnemyEcl_SetRotateSprite,
    [ECL_OP_SET_BOSS_LIVES] = EnemyEcl_SetBossLives,
    [ECL_OP_SET_NO_CALL_STACK] = EnemyEcl_SetNoCallStack,
    [ECL_OP_DEATH_SUB_ON_TIMER] = EnemyEcl_DeathSubOnTimer,
    [ECL_OP_SET_KEEP_SPELL_CARD] = EnemyEcl_SetKeepSpellCard,
    [ECL_OP_SET_GRAZEABLE] = EnemyEcl_SetGrazeable,
    [ECL_OP_SET_BOSS_SECTION] = EnemyEcl_SetBossSection,
    [ECL_OP_SET_INVULNERABLE] = EnemyEcl_SetInvulnerable,
    [ECL_OP_SET_SPELL_CIRCLE] = EnemyEcl_SetSpellCircle,
    [ECL_OP_SET_HALTED_BY_BOMB] = EnemyEcl_SetHaltedByBomb,
    [ECL_OP_START_LAST_SPELL] = EnemyEcl_StartLastSpell,
    [ECL_OP_SET_PHASE_LIFE] = EnemyEcl_SetPhaseLife,
    [ECL_OP_SET_INTANGIBLE_IN_BOMB] = EnemyEcl_SetIntangibleInBomb,
    [ECL_OP_FREEZE_SPELL_BONUS] = EnemyEcl_FreezeSpellBonus,
    [ECL_OP_NOP_84] = EnemyEcl_Nop,
    [ECL_OP_NOP_85] = EnemyEcl_Nop,
    [ECL_OP_GET_BOSS_INT] = EnemyEcl_GetBossInt,
    [ECL_OP_GET_BOSS_FLOAT] = EnemyEcl_GetBossFloat,
    [ECL_OP_INTERRUPT] = EnemyEcl_InterruptSub,
    [ECL_OP_START_THREAD] = EnemyEcl_StartThread,
    [ECL_OP_CALL_FUNC] = EnemyEcl_CallFunc,
    [ECL_OP_SET_FRAME_FUNC] = EnemyEcl_SetFrameFunc,
    [ECL_OP_ADD_TIME] = EnemyEcl_AddTime,
    [ECL_OP_POLAR] = EnemyEcl_Polar,
    [ECL_OP_RANDOM_SIDE_ANGLE] = EnemyEcl_RandomSideAngle,
    [ECL_OP_RANDOM_ANGLE_TO_ROOM] = EnemyEcl_RandomAngleToRoom,
};

static ECL_STEP M_RunInstr(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const M_HANDLER handler = m_Handlers[instr->opcode];
    if (handler == nullptr) {
        LOG_FATAL("opcode %d is not ported", instr->opcode);
    }
    return handler(enemy, instr, pc);
}

// Runs the instructions of the running context that are due this frame.
static M_CONTEXT M_RunContext(ENEMY *const enemy)
{
    int32_t pc;
restart:
    pc = enemy->script.current->pc;
    if (enemy->script.pending_interrupt >= 0) {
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
            Timer_SubAt(&state->timer, 1, GameTime_GetSpeed());
            break;
        }
        ECL_INSTR *const instr = EnemyEcl_GetInstr(state->sub, pc);
        if (state->timer.current != instr->time) {
            break;
        }
        ASSERT(instr->time != -1);
        const uint8_t mask = M_DifficultyMask() | enemy->script.youkai_mask;
        if ((instr->difficulty_mask & mask) != mask) {
            pc++;
            continue;
        }
        switch (M_RunInstr(enemy, instr, &pc)) {
        case ECL_STEP_NEXT:
            pc++;
            break;
        case ECL_STEP_JUMP:
            break;
        case ECL_STEP_RESTART:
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
    Timer_TickAt(&state->timer, GameTime_GetSpeed());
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

void EnemyEcl_StartSub(ECL_STATE *const state, const int16_t sub)
{
    if (sub < 0) {
        return;
    }
    ASSERT(EnemyEcl_IsSub(sub));
    state->pc = 0;
    Timer_Set(&state->timer, 0);
    Timer_Set(&state->wait, 0);
    state->sub = sub;
}

ECL_RUN EnemyEcl_RunEnemy(ENEMY *const enemy)
{
    enemy->script.current_stack = enemy->script.stack;
    enemy->script.current = &enemy->script.state;
    enemy->script.depth = enemy->script.saved_depth;
    for (int32_t thread = -1; thread < ECL_THREAD_COUNT;
         thread = M_NextThread(enemy, thread)) {
        switch (M_RunContext(enemy)) {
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
    EnemyEcl_StartSub(state, sub);
    EnemyEcl_CopySharedVars(&state->vars);
    if (!enemy->flags.no_call_stack && enemy->script.depth < M_MAX_DEPTH) {
        enemy->script.depth++;
    }
}
