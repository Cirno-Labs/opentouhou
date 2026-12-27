#include "th095/enemy/ecl/vm.h"

#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/player.h"
#include "th095/sound.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/math/x87.h"

#include <math.h>
#include <string.h>

#define M_CURVE_HERMITE 7

typedef ECL_STEP (*M_HANDLER)(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);

#define M_HANDLER_ENTRY(name, value, handler) [value] = EnemyEcl_##handler,
static const M_HANDLER m_Handlers[ECL_OP_COUNT] = { ECL_OPS(M_HANDLER_ENTRY) };
#undef M_HANDLER_ENTRY

// The functions that CALL_FUNC and SET_FRAME_FUNC name, 0 to
// M_FUNC_COUNT - 1: each unported one is logged once, and the numbers
// outside the range once together.
#define M_FUNC_COUNT 22
static bool m_FuncLogged[M_FUNC_COUNT + 1];

// Function 0, the boss's death: bullet.anm's burst and particles at the
// enemy, the death sound and the game slowed to M_DEATH_SPEED.
#define M_FUNC_DEATH 0
#define M_SCRIPT_DEATH_PARTICLE 0x122
#define M_SCRIPT_DEATH_BURST 0x123
#define M_DEATH_PARTICLES 32
#define M_DEATH_SPEED 0.25f

// Function 1: an enemy on subroutine 0, with life 1, at each bullet at
// least 64 pixels wide.
#define M_FUNC_WIDE_BULLET_ENEMIES 1
#define M_WIDE_BULLET_WIDTH 64.0f
#define M_WIDE_BULLET_SUB 0
#define M_WIDE_BULLET_LIFE 1

static void M_LogFunc(const int32_t func)
{
    const bool known = func >= 0 && func < M_FUNC_COUNT;
    const int32_t slot = known ? func : M_FUNC_COUNT;
    if (!m_FuncLogged[slot]) {
        LOG_WARNING("ECL function %d is not ported", func);
        m_FuncLogged[slot] = true;
    }
}

static void M_Advance(FRAME_TIMER *const timer, const float delta)
{
    FrameTimer_Advance(timer, delta, GameTime_GetSpeed());
}

// Returns whether the test of opcode, a JUMP_*_INT one, passes for two
// values that compare as less and equal give.
static bool M_Test(const int16_t opcode, const bool less, const bool equal)
{
    switch ((ECL_OP)opcode) {
    case ECL_OP_JUMP_EQUAL_INT:
        return equal;
    case ECL_OP_JUMP_NOT_EQUAL_INT:
        return !equal;
    case ECL_OP_JUMP_LESS_INT:
        return less;
    case ECL_OP_JUMP_LESS_EQUAL_INT:
        return less || equal;
    case ECL_OP_JUMP_GREATER_INT:
        return !less && !equal;
    default:
        return !less;
    }
}

static bool M_Compare(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t index = instr->opcode - ECL_OP_JUMP_EQUAL_INT;
    const int16_t opcode = (int16_t)(ECL_OP_JUMP_EQUAL_INT + index / 2 * 2);
    if (index % 2 == 0) {
        const int32_t a = EnemyEcl_GetIntArg(enemy, instr, 0);
        const int32_t b = EnemyEcl_GetIntArg(enemy, instr, 1);
        return M_Test(opcode, a < b, a == b);
    }
    const float a = EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float b = EnemyEcl_GetFloatArg(enemy, instr, 1);
    if (isnan(a) || isnan(b)) {
        return opcode == ECL_OP_JUMP_NOT_EQUAL_INT;
    }
    return M_Test(opcode, a < b, a == b);
}

static ECL_STEP M_JumpTo(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t time_word,
    int32_t *const pc)
{
    FrameTimer_Set(&enemy->script.state->time, instr->args[time_word].i);
    *pc = instr->target;
    return ECL_STEP_JUMP;
}

static float M_ApplyEase(const int32_t ease, float t)
{
    switch ((ECL_EASE)ease) {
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

static void M_RunCurve(ENEMY *const enemy, ECL_INTERP *const c, const float t)
{
    const float p0 = EnemyEcl_GetFloatOperand(enemy, c->params[0]);
    const float p1 = EnemyEcl_GetFloatOperand(enemy, c->params[1]);
    float value = (p1 - p0) * t + p0;
    if (c->curve == M_CURVE_HERMITE) {
        const float p2 = EnemyEcl_GetFloatOperand(enemy, c->params[2]);
        const float p3 = EnemyEcl_GetFloatOperand(enemy, c->params[3]);
        const float w0 = (t - 1.0f) * (t - 1.0f) * (2.0f * t + 1.0f);
        const float w1 = t * t * (3.0f - 2.0f * t);
        const float w2 = (1.0f - t) * (1.0f - t) * t;
        const float w3 = (t - 1.0f) * t * t;
        value = w0 * p0 + w1 * p1 + w2 * p2 + w3 * p3;
    }
    *EnemyEcl_GetFloatVarOf(enemy, &c->var) = value;
}

// Returns whether a curve set the position of enemy.
static bool M_RunCurves(ENEMY *const enemy)
{
    bool moved = false;
    for (int32_t i = 0; i < ECL_INTERP_COUNT; i++) {
        ECL_INTERP *const c = &enemy->script.state->interps[i];
        if (!c->active) {
            continue;
        }
        FrameTimer_Tick(&c->timer, GameTime_GetSpeed());
        if (c->timer.current >= c->duration) {
            FrameTimer_Set(&c->timer, c->duration);
        }
        const float t = (float)c->timer.current / (float)c->duration;
        M_RunCurve(enemy, c, M_ApplyEase(c->ease, t));
        if (c->timer.current >= c->duration) {
            c->active = false;
        }
        const int32_t var = (int32_t)c->var;
        moved = moved || (var >= ECL_VAR_POS_X && var <= ECL_VAR_POS_Z);
    }
    return moved;
}

static void M_RunFrameTail(ENEMY *const enemy)
{
    if (enemy->script.state->frame_func >= 0) {
        M_LogFunc(enemy->script.state->frame_func);
    }
    const VEC3 saved = enemy->pos;
    if (M_RunCurves(enemy)) {
        enemy->velocity.x = enemy->pos.x - saved.x;
        enemy->velocity.y = enemy->pos.y - saved.y;
        enemy->angle = X87_Atan2(enemy->velocity.y, enemy->velocity.x);
        enemy->pos = saved;
    }
}

static void M_EnterSlot(ENEMY *const enemy, const int32_t next)
{
    ECL_SCRIPT *const script = &enemy->script;
    script->state->pc = next;
    if (!script->no_call_stack) {
        script->running_stack[script->depth] = script->main;
    }
    EnemyEcl_StartSub(&script->main, script->slots[script->pending_slot]);
    if (script->depth < ECL_STACK_DEPTH - 1) {
        script->depth++;
    }
    script->pending_slot = -1;
}

typedef enum {
    M_CONTEXT_DONE, // the frame of the context is over
    M_CONTEXT_ENDED, // a return ended it; its frame's tail is skipped
    M_CONTEXT_DELETE,
} M_CONTEXT;

static M_CONTEXT M_RunContext(ENEMY *const enemy)
{
    ECL_STATE *const state = enemy->script.state;
    if (enemy->script.pending_slot >= 0) {
        M_EnterSlot(enemy, state->pc);
    }
    int32_t pc = state->pc;
    while (true) {
        enemy->world_pos = Vec3_Add(enemy->pos, enemy->pos_offset);
        if (state->wait.current > 0) {
            M_Advance(&state->wait, -1.0f);
            M_Advance(&state->time, -1.0f);
            break;
        }
        ECL_INSTR *const instr = EnemyEcl_GetInstr(state->sub, pc);
        if (state->time.current != instr->time) {
            break;
        }
        const M_HANDLER handler =
            instr->opcode >= 0 && instr->opcode < ECL_OP_COUNT
            ? m_Handlers[instr->opcode]
            : nullptr;
        const ECL_STEP step =
            handler != nullptr ? handler(enemy, instr, &pc) : ECL_STEP_NEXT;
        switch (step) {
        case ECL_STEP_NEXT:
            pc++;
            break;
        case ECL_STEP_JUMP:
            break;
        case ECL_STEP_RESTART:
            if (enemy->script.pending_slot >= 0) {
                M_EnterSlot(enemy, state->pc);
            }
            pc = state->pc;
            break;
        case ECL_STEP_DELETE:
            return M_CONTEXT_DELETE;
        case ECL_STEP_END_CONTEXT:
            return M_CONTEXT_ENDED;
        }
    }
    if (enemy->life > 0) {
        M_RunFrameTail(enemy);
    }
    state->pc = pc;
    FrameTimer_Tick(&state->time, GameTime_GetSpeed());
    return M_CONTEXT_DONE;
}

static void M_Select(ENEMY *const enemy, const int32_t thread)
{
    ECL_SCRIPT *const script = &enemy->script;
    if (thread < 0) {
        script->state = &script->main;
        script->running_stack = script->stack;
        script->depth = script->main_depth;
        return;
    }
    ECL_THREAD *const t = script->threads[thread];
    script->state = &t->state;
    script->running_stack = t->stack;
    script->depth = t->depth;
    t->state.thread = thread + 1;
}

void EnemyEcl_Init(ECL_SCRIPT *const script)
{
    memset(script, 0, sizeof(*script));
    script->main.frame_func = -1;
    for (int32_t i = 0; i < ECL_STACK_DEPTH; i++) {
        script->stack[i].frame_func = -1;
    }
    script->pending_slot = -1;
    script->capture_sub = -1;
    for (int32_t i = 0; i < ECL_SCHEDULE_COUNT; i++) {
        script->schedule_photos[i] = -1;
    }
}

void EnemyEcl_FreeThreads(ECL_SCRIPT *const script)
{
    for (int32_t i = 0; i < ECL_THREAD_COUNT; i++) {
        Mem_Free(script->threads[i]);
        script->threads[i] = nullptr;
    }
}

void EnemyEcl_StartSub(ECL_STATE *const state, const int16_t sub)
{
    if (sub < 0) {
        return;
    }
    state->sub = sub;
    state->pc = 0;
    FrameTimer_Set(&state->time, 0);
    FrameTimer_Set(&state->wait, 0);
}

ECL_RUN EnemyEcl_RunEnemy(ENEMY *const enemy)
{
    for (int32_t thread = -1; thread < ECL_THREAD_COUNT; thread++) {
        if (thread >= 0 && enemy->script.threads[thread] == nullptr) {
            continue;
        }
        M_Select(enemy, thread);
        const M_CONTEXT result = M_RunContext(enemy);
        if (result == M_CONTEXT_DELETE) {
            return ECL_RUN_DELETE;
        }
        if (result == M_CONTEXT_DONE) {
            if (thread < 0) {
                enemy->script.main_depth = enemy->script.depth;
            } else {
                enemy->script.threads[thread]->depth = enemy->script.depth;
            }
        }
    }
    M_Select(enemy, -1);
    EnemyEcl_UpdateMovement(enemy);
    EnemyEcl_UpdateShots(enemy);
    EnemyEcl_UpdateTurn(enemy);
    return ECL_RUN_CONTINUE;
}

ECL_STEP EnemyEcl_Nop(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Delete(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    return ECL_STEP_DELETE;
}

ECL_STEP EnemyEcl_Wait(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t frames = EnemyEcl_GetIntArg(enemy, instr, 0);
    FrameTimer_Set(&enemy->script.state->wait, frames);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Loop(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    --*EnemyEcl_GetIntVar(enemy, instr, 2);
    if (EnemyEcl_GetIntArg(enemy, instr, 2) <= 0) {
        return ECL_STEP_NEXT;
    }
    return M_JumpTo(enemy, instr, 0, pc);
}

ECL_STEP EnemyEcl_Jump(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    return M_JumpTo(enemy, instr, 0, pc);
}

ECL_STEP EnemyEcl_JumpIf(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (!M_Compare(enemy, instr)) {
        return ECL_STEP_NEXT;
    }
    return M_JumpTo(enemy, instr, 2, pc);
}

ECL_STEP EnemyEcl_CallSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    ECL_SCRIPT *const script = &enemy->script;
    ECL_STATE *const state = script->state;
    state->pc = *pc + 1;
    if (!script->no_call_stack) {
        script->running_stack[script->depth] = *state;
    }
    EnemyEcl_StartSub(state, (int16_t)instr->args[0].i);
    state->vars.args = *EnemyEcl_GetCallArgs();
    if (!script->no_call_stack && script->depth < ECL_STACK_DEPTH - 1) {
        script->depth++;
    }
    return ECL_STEP_RESTART;
}

ECL_STEP EnemyEcl_Return(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    ECL_SCRIPT *const script = &enemy->script;
    if (script->no_call_stack) {
        LOG_WARNING("ECL return without a call stack");
    }
    script->depth--;
    if (script->depth >= 0) {
        *script->state = script->running_stack[script->depth];
        return ECL_STEP_RESTART;
    }
    const int32_t thread = script->state->thread - 1;
    if (thread >= 0) {
        Mem_Free(script->threads[thread]);
        script->threads[thread] = nullptr;
    }
    M_Select(enemy, -1);
    return ECL_STEP_END_CONTEXT;
}

ECL_STEP EnemyEcl_CallSlot(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->script.pending_slot = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->script.state->pc = *pc + 1;
    return ECL_STEP_RESTART;
}

ECL_STEP EnemyEcl_StartThread(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    Mem_Free(enemy->script.threads[index]);
    enemy->script.threads[index] = nullptr;
    const int32_t sub = EnemyEcl_GetIntArg(enemy, instr, 1);
    if (sub < 0) {
        return ECL_STEP_NEXT;
    }
    ECL_THREAD *const thread = Mem_AllocZ(sizeof(ECL_THREAD));
    enemy->script.threads[index] = thread;
    EnemyEcl_StartSub(&thread->state, (int16_t)sub);
    thread->state.frame_func = -1;
    thread->state.vars = enemy->script.state->vars;
    return ECL_STEP_NEXT;
}

static void M_RunDeath(const ENEMY *const enemy)
{
    const VEC3 pos = Player_ToScreen(enemy->pos);
    Anm_SpawnAt(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_DEATH_BURST, pos);
    for (int32_t i = 0; i < M_DEATH_PARTICLES; i++) {
        Anm_SpawnAt(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_DEATH_PARTICLE, pos);
    }
    Sound_PlayEffect(SOUND_EFFECT_ENEMY_DEATH_BIG);
    GameTime_SlowDown(M_DEATH_SPEED);
}

static void M_SpawnAtWideBullets(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        const ANM_SPRITE *const sprite = bullet->vm.sprite_data;
        if (bullet->state == BULLET_FREE || sprite == nullptr
            || sprite->width < M_WIDE_BULLET_WIDTH) {
            continue;
        }
        const VEC3 pos = bullet->pos;
        EnemyPool_Spawn(
            M_WIDE_BULLET_SUB, pos, M_WIDE_BULLET_LIFE, 0, 0, false);
    }
}

ECL_STEP EnemyEcl_CallFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t func = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (func == M_FUNC_DEATH) {
        M_RunDeath(enemy);
    } else if (func == M_FUNC_WIDE_BULLET_ENEMIES) {
        M_SpawnAtWideBullets();
    } else {
        M_LogFunc(func);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetFrameFunc(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t func = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->script.state->frame_func = func >= 0 ? func : -1;
    enemy->script.state->frame_instr = instr;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AddTime(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t frames = EnemyEcl_GetIntArg(enemy, instr, 0);
    M_Advance(&enemy->script.state->time, (float)frames);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetNoCallStack(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->script.no_call_stack = (instr->args[0].i & 0xff) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetInterp(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    for (int32_t i = 0; i < ECL_INTERP_COUNT; i++) {
        ECL_INTERP *const c = &enemy->script.state->interps[i];
        if (c->active && c->var != instr->args[0].f) {
            continue;
        }
        FrameTimer_Set(&c->timer, 0);
        c->var = instr->args[0].f;
        c->duration = EnemyEcl_GetIntArg(enemy, instr, 1);
        c->curve = EnemyEcl_GetIntArg(enemy, instr, 2);
        c->ease = EnemyEcl_GetIntArg(enemy, instr, 3);
        c->active = true;
        for (int32_t p = 0; p < 4; p++) {
            c->params[p] = EnemyEcl_GetFloatArg(enemy, instr, 4 + p);
        }
        break;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Lerp(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float from = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float delta = EnemyEcl_GetFloatArg(enemy, instr, 1) - from;
    const float t = EnemyEcl_GetFloatArg(enemy, instr, 3);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = delta * t + from;
    return ECL_STEP_NEXT;
}
