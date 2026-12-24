#include "th10/anm/vm.h"

#include "th10/anm/lists.h"
#include "th10/game_time.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

typedef enum {
    M_OP_END = -1,
    M_OP_NOP = 0,
    M_OP_DELETE = 1,
    M_OP_STATIC = 2,
    M_OP_SPRITE = 3,
    M_OP_JUMP = 4,
    M_OP_LOOP = 5,
    M_OP_SET_INT = 6,
    M_OP_SET_FLOAT = 7,
    M_OP_ADD_INT = 8,
    M_OP_ADD_FLOAT = 9,
    M_OP_SUB_INT = 10,
    M_OP_SUB_FLOAT = 11,
    M_OP_MUL_INT = 12,
    M_OP_MUL_FLOAT = 13,
    M_OP_DIV_INT = 14,
    M_OP_DIV_FLOAT = 15,
    M_OP_MOD_INT = 16,
    M_OP_MOD_FLOAT = 17,
    M_OP_ADD3_INT = 18,
    M_OP_ADD3_FLOAT = 19,
    M_OP_SUB3_INT = 20,
    M_OP_SUB3_FLOAT = 21,
    M_OP_MUL3_INT = 22,
    M_OP_MUL3_FLOAT = 23,
    M_OP_DIV3_INT = 24,
    M_OP_DIV3_FLOAT = 25,
    M_OP_MOD3_INT = 26,
    M_OP_MOD3_FLOAT = 27,
    M_OP_JUMP_EQ_INT = 28,
    M_OP_JUMP_EQ_FLOAT = 29,
    M_OP_JUMP_NE_INT = 30,
    M_OP_JUMP_NE_FLOAT = 31,
    M_OP_JUMP_LT_INT = 32,
    M_OP_JUMP_LT_FLOAT = 33,
    M_OP_JUMP_LE_INT = 34,
    M_OP_JUMP_LE_FLOAT = 35,
    M_OP_JUMP_GT_INT = 36,
    M_OP_JUMP_GT_FLOAT = 37,
    M_OP_JUMP_GE_INT = 38,
    M_OP_JUMP_GE_FLOAT = 39,
    M_OP_RAND_INT = 40,
    M_OP_RAND_FLOAT = 41,
    M_OP_SIN = 42,
    M_OP_COS = 43,
    M_OP_TAN = 44,
    M_OP_ACOS = 45,
    M_OP_ATAN = 46,
    M_OP_NORMALIZE_ANGLE = 47,
    M_OP_POS = 48,
    M_OP_ROTATION = 49,
    M_OP_SCALE = 50,
    M_OP_ALPHA = 51,
    M_OP_COLOR = 52,
    M_OP_ROTATION_SPEED = 53,
    M_OP_SCALE_SPEED = 54,
    M_OP_FADE = 55,
    M_OP_EASE_POS = 56,
    M_OP_EASE_COLOR = 57,
    M_OP_EASE_ALPHA = 58,
    M_OP_EASE_ROTATION = 59,
    M_OP_EASE_SCALE = 60,
    M_OP_FLIP_X = 61,
    M_OP_FLIP_Y = 62,
    M_OP_STOP = 63,
    M_OP_LABEL = 64,
    M_OP_ANCHOR = 65,
    M_OP_BLEND = 66,
    M_OP_DRAW_MODE = 67,
    M_OP_LAYER = 68,
    M_OP_STOP_HIDDEN = 69,
    M_OP_SCROLL_SPEED_U = 70,
    M_OP_SCROLL_SPEED_V = 71,
    M_OP_VISIBLE = 72,
    M_OP_FLAG_11 = 73,
    M_OP_FOLLOW_SCROLL = 74,
    M_OP_WAIT = 75,
    M_OP_COLOR2 = 76,
    M_OP_ALPHA2 = 77,
    M_OP_EASE_COLOR2 = 78,
    M_OP_EASE_ALPHA2 = 79,
    M_OP_USE_COLOR2 = 80,
    M_OP_RETURN = 81,
    M_OP_FLAG_27 = 82,
    M_OP_BAKE_OFFSET = 83,
    M_OP_STRIP = 84,
    M_OP_FLAG_28 = 85,
    M_OP_FULL_SPEED = 86,
    M_OP_RANDOM_SOURCE = 87,
    M_OP_SPAWN_PRIMARY_BACK = 88,
    M_OP_POINT_FILTER = 89,
    M_OP_SPAWN_SECONDARY_BACK = 90,
    M_OP_SPAWN_PRIMARY_FRONT = 91,
    M_OP_SPAWN_SECONDARY_FRONT = 92,
} M_OP;

typedef enum {
    M_VAR_INT0 = 10000,
    M_VAR_INT3 = 10003,
    M_VAR_FLOAT0 = 10004,
    M_VAR_FLOAT3 = 10007,
    M_VAR_INT4 = 10008,
    M_VAR_INT5 = 10009,
    M_VAR_RAND_ANGLE = 10010,
    M_VAR_RAND_FLOAT = 10011,
    M_VAR_RAND_SIGNED = 10012,
    M_VAR_POS_X = 10013,
    M_VAR_POS_Z = 10015,
    M_VAR_CAMERA_X = 10016,
    M_VAR_CAMERA_Z = 10018,
    M_VAR_DIRECTION_X = 10019,
    M_VAR_DIRECTION_Z = 10021,
} M_VAR;

static uint32_t m_PresentationGeneration;
static RANDOM_STATE m_EffectRandom;
// Holds 1 while a full_speed VM steps, and the VMs it starts with it.
static float m_ForcedSpeed;
static ANM_STAGE_VIEW m_StageView;

// The angle between two spokes of a ring, 2 pi / 31.
#define M_RING_STEP 0.20268340408802032f

const RANDOM_STATE *const g_EffectRandom = &m_EffectRandom;
void Anm_EffectRandomSeed(const uint16_t seed)
{
    RandomState_Seed(&m_EffectRandom, seed);
}

uint16_t Anm_EffectRandomU16(void)
{
    return RandomState_U16(&m_EffectRandom);
}

uint32_t Anm_EffectRandomU32(void)
{
    return RandomState_U32(&m_EffectRandom);
}

uint32_t Anm_EffectRandomU32InRange(const uint32_t range)
{
    return RandomState_U32InRange(&m_EffectRandom, range);
}

float Anm_EffectRandomF32(void)
{
    return RandomState_F32(&m_EffectRandom);
}

float Anm_EffectRandomF32Signed(void)
{
    return RandomState_F32Signed(&m_EffectRandom);
}

void Anm_SetStageView(const ANM_STAGE_VIEW *const view)
{
    m_StageView = *view;
}

const ANM_STAGE_VIEW *Anm_GetStageView(void)
{
    return &m_StageView;
}

void Anm_RenewPresentation(ANM_VM *const vm)
{
    ASSERT(m_PresentationGeneration != UINT32_MAX);
    vm->presentation_generation = ++m_PresentationGeneration;
}

// Zeroes all of vm, as the original does for a missing script. The strip
// and the ring are the port's allocations, so they are freed first.
static void M_Clear(ANM_VM *const vm)
{
    Mem_Free(vm->strip);
    Mem_Free(vm->ring);
    memset(vm, 0, sizeof(*vm));
    vm->file = -1;
    vm->sprite = -1;
    vm->pc = -1;
    Anm_RenewPresentation(vm);
}

// The reset that both the original's VM reset (0x00401de0) and its script
// change (0x0043e8b0) do: white, no interpolation running, and its low flag
// word set to visible, shown and rotation_changed alone.
static void M_ResetLook(ANM_VM *const vm)
{
    vm->color = COLOR_WHITE;
    vm->pos_interp.end_time = 0;
    vm->color_interp.end_time = 0;
    vm->alpha_interp.end_time = 0;
    vm->rotation_interp.end_time = 0;
    vm->scale_interp.end_time = 0;
    vm->color2_interp.end_time = 0;
    vm->alpha2_interp.end_time = 0;
    vm->visible = true;
    vm->shown = true;
    vm->rotation_changed = true;
    vm->scale_changed = false;
    vm->blend_mode = ANM_BLEND_ALPHA;
    vm->move_origin = false;
    vm->flip_x = false;
    vm->flip_y = false;
    vm->flag_11 = false;
    vm->stopped = false;
    vm->follow_scroll = false;
    vm->use_color2 = false;
}

void Anm_InitVm(ANM_VM *const vm)
{
    const VEC3 pos_offset = vm->pos_offset;
    const int32_t layer = vm->layer;
    M_Clear(vm);
    vm->pos_offset = pos_offset;
    vm->layer = layer;
    M_ResetLook(vm);
    vm->scale_x = 1.0f;
    vm->scale_y = 1.0f;
    vm->matrix = Mat4_Identity();
    vm->time.previous = -999999;
    // The original's reset (0x00401de0) clears its flag 0x40000000 too.
    vm->game_random = true;
}

void Anm_ChangeScript(
    ANM_VM *const vm, const int32_t slot, const int32_t script)
{
    const ANM_FILE *const file = Anm_GetFile(slot);
    if (file == nullptr || script < 0 || script >= file->script_count) {
        M_Clear(vm);
        return;
    }
    vm->script_index = (int16_t)script;
    vm->file = slot;
    // The original takes a horizontal flip, not a vertical one, back out of
    // the scale before the reset, and starts the script hidden.
    if (vm->flip_x) {
        vm->scale_x = -vm->scale_x;
    }
    M_ResetLook(vm);
    vm->visible = false;
    vm->script = &file->scripts[script];
    vm->pc = 0;
    FrameTimer_Reset(&vm->time);
    Anm_Step(vm);
}

void Anm_StartScript(ANM_VM *const vm, const int32_t slot, const int32_t script)
{
    const ANM_FILE *const file = Anm_GetFile(slot);
    if (file == nullptr || script < 0 || script >= file->script_count) {
        M_Clear(vm);
        return;
    }
    Anm_InitVm(vm);
    Anm_ChangeScript(vm, slot, script);
}

void Anm_SetSprite(ANM_VM *const vm, const int32_t sprite)
{
    const ANM_FILE *const file = Anm_GetFile(vm->file);
    if (file == nullptr || sprite < 0 || sprite >= file->sprite_count) {
        return;
    }
    const ANM_SPRITE *const data = &file->sprites[sprite];
    if (vm->sprite != sprite || vm->sprite_data != data) {
        Anm_RenewPresentation(vm);
    }
    vm->sprite = (int16_t)sprite;
    vm->sprite_data = data;
    vm->sprite_width = data->width;
    vm->sprite_height = data->height;
    vm->matrix = Mat4_Identity();
    vm->size_matrix = Mat4_Identity();
    vm->matrix.m[0][0] = vm->sprite_width / 256.0f;
    vm->matrix.m[1][1] = vm->sprite_height / 256.0f;
    vm->size_matrix.m[0][0] =
        vm->sprite_width / data->texture_width * data->scale_x;
    vm->size_matrix.m[1][1] =
        vm->sprite_height / data->texture_height * data->scale_y;
    vm->draw_matrix = vm->matrix;
}

void Anm_SetSpriteFrom(
    ANM_VM *const vm, const int32_t slot, const int32_t sprite)
{
    const ANM_FILE *const file = Anm_GetFile(slot);
    if (file == nullptr || sprite < 0 || sprite >= file->sprite_count) {
        return;
    }
    vm->file = slot;
    Anm_SetSprite(vm, sprite);
}

static int32_t M_IntValue(const ANM_VM *const vm, const int32_t value)
{
    if (value >= M_VAR_INT0 && value <= M_VAR_INT3) {
        return vm->int_vars[value - M_VAR_INT0];
    }
    if (value >= M_VAR_FLOAT0 && value <= M_VAR_FLOAT3) {
        return X87_Ftol(vm->float_vars[value - M_VAR_FLOAT0]);
    }
    if (value == M_VAR_INT4 || value == M_VAR_INT5) {
        return vm->int_vars[value - M_VAR_INT4 + 4];
    }
    return value;
}

static float M_RandomF32(const ANM_VM *const vm)
{
    return vm->game_random ? Random_F32() : Anm_EffectRandomF32();
}

static float M_RandomF32Signed(const ANM_VM *const vm)
{
    return vm->game_random ? Random_F32Signed() : Anm_EffectRandomF32Signed();
}

static float M_FloatValue(const ANM_VM *const vm, const float value)
{
    const int32_t n = X87_Ftol(value);
    if (n >= M_VAR_INT0 && n <= M_VAR_INT3) {
        return (float)vm->int_vars[n - M_VAR_INT0];
    }
    if (n >= M_VAR_FLOAT0 && n <= M_VAR_FLOAT3) {
        return vm->float_vars[n - M_VAR_FLOAT0];
    }
    if (n == M_VAR_INT4 || n == M_VAR_INT5) {
        return (float)vm->int_vars[n - M_VAR_INT4 + 4];
    }
    if (n >= M_VAR_POS_X && n <= M_VAR_POS_Z) {
        return (&vm->pos.x)[n - M_VAR_POS_X];
    }
    if (n >= M_VAR_CAMERA_X && n <= M_VAR_CAMERA_Z) {
        return (&m_StageView.position.x)[n - M_VAR_CAMERA_X];
    }
    if (n >= M_VAR_DIRECTION_X && n <= M_VAR_DIRECTION_Z) {
        return (&m_StageView.direction.x)[n - M_VAR_DIRECTION_X];
    }
    switch (n) {
    case M_VAR_RAND_ANGLE:
        return M_RandomF32Signed(vm) * MATH_PI;
    case M_VAR_RAND_FLOAT:
        return M_RandomF32(vm);
    case M_VAR_RAND_SIGNED:
        return M_RandomF32Signed(vm);
    default:
        return value;
    }
}

static bool M_IsVar(const ANM_INSTR *const instr, const int32_t n)
{
    return (instr->param_mask & (1u << n)) != 0;
}

static int32_t M_Int(
    const ANM_VM *const vm, const ANM_INSTR *const instr, const int32_t n)
{
    const int32_t value = instr->args[n].i;
    return M_IsVar(instr, n) ? M_IntValue(vm, value) : value;
}

static float M_Float(
    const ANM_VM *const vm, const ANM_INSTR *const instr, const int32_t n)
{
    const float value = instr->args[n].f;
    return M_IsVar(instr, n) ? M_FloatValue(vm, value) : value;
}

// Returns the variable that args[0] names, or args[0] itself.
static int32_t *M_IntDest(ANM_VM *const vm, ANM_INSTR *const instr)
{
    const int32_t value = instr->args[0].i;
    if (M_IsVar(instr, 0)) {
        if (value >= M_VAR_INT0 && value <= M_VAR_INT3) {
            return &vm->int_vars[value - M_VAR_INT0];
        }
        if (value == M_VAR_INT4 || value == M_VAR_INT5) {
            return &vm->int_vars[value - M_VAR_INT4 + 4];
        }
    }
    return &instr->args[0].i;
}

static float *M_FloatDest(ANM_VM *const vm, ANM_INSTR *const instr)
{
    if (M_IsVar(instr, 0)) {
        const int32_t n = X87_Ftol(instr->args[0].f);
        if (n >= M_VAR_FLOAT0 && n <= M_VAR_FLOAT3) {
            return &vm->float_vars[n - M_VAR_FLOAT0];
        }
        if (n >= M_VAR_POS_X && n <= M_VAR_POS_Z) {
            return &(&vm->pos.x)[n - M_VAR_POS_X];
        }
    }
    return &instr->args[0].f;
}

// Wraps like the original's 32-bit integer arithmetic.
static int32_t M_Add(const int32_t a, const int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t M_Sub(const int32_t a, const int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t M_Mul(const int32_t a, const int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static float M_Acos(const float x)
{
    return X87_Atan2(X87_Sqrt(1.0f - x * x), x);
}

static float M_Atan(const float x)
{
    return X87_Atan2(x, 1.0f);
}

static bool M_CompareInt(const int16_t op, const int32_t a, const int32_t b)
{
    switch (op) {
    case M_OP_JUMP_EQ_INT:
        return a == b;
    case M_OP_JUMP_NE_INT:
        return a != b;
    case M_OP_JUMP_LT_INT:
        return a < b;
    case M_OP_JUMP_LE_INT:
        return a <= b;
    case M_OP_JUMP_GT_INT:
        return a > b;
    default:
        return a >= b;
    }
}

static bool M_CompareFloat(const int16_t op, const float a, const float b)
{
    switch (op) {
    case M_OP_JUMP_EQ_FLOAT:
        return a == b;
    case M_OP_JUMP_NE_FLOAT:
        return a != b;
    case M_OP_JUMP_LT_FLOAT:
        return a < b;
    case M_OP_JUMP_LE_FLOAT:
        return a <= b;
    case M_OP_JUMP_GT_FLOAT:
        return a > b;
    default:
        return a >= b;
    }
}

// Returns whether the comparison jump instr is taken.
static bool M_Compare(const ANM_VM *const vm, const ANM_INSTR *const instr)
{
    if ((instr->opcode - M_OP_JUMP_EQ_INT) % 2 != 0) {
        const float a = M_Float(vm, instr, 0);
        const float b = M_Float(vm, instr, 1);
        return M_CompareFloat(instr->opcode, a, b);
    }
    const int32_t a = M_Int(vm, instr, 0);
    const int32_t b = M_Int(vm, instr, 1);
    return M_CompareInt(instr->opcode, a, b);
}

static float M_Power(const float x, const int32_t n)
{
    float power = x;
    for (int32_t i = 1; i < n; i++) {
        power *= x;
    }
    return power;
}

static float M_EaseInOut(const float x, const int32_t n)
{
    if (x < 1.0f) {
        return M_Power(x, n) * 0.5f;
    }
    return (2.0f - M_Power(2.0f - x, n)) * 0.5f;
}

static float M_EaseOutIn(const float x, const int32_t n)
{
    if (x < 1.0f) {
        return 0.5f - M_Power(1.0f - x, n) * 0.5f;
    }
    return M_Power(x - 1.0f, n) * 0.5f + 0.5f;
}

float Anm_Ease(const int32_t mode, const float elapsed, const float end)
{
    const float t = elapsed / end;
    switch (mode) {
    case ANM_EASE_IN2:
    case ANM_EASE_IN3:
    case ANM_EASE_IN4:
        return M_Power(t, mode - ANM_EASE_IN2 + 2);
    case ANM_EASE_OUT2:
    case ANM_EASE_OUT3:
    case ANM_EASE_OUT4:
        return 1.0f - M_Power(1.0f - t, mode - ANM_EASE_OUT2 + 2);
    case ANM_EASE_IN_OUT2:
    case ANM_EASE_IN_OUT3:
    case ANM_EASE_IN_OUT4:
        return M_EaseInOut(t + t, mode - ANM_EASE_IN_OUT2 + 2);
    case ANM_EASE_OUT_IN2:
    case ANM_EASE_OUT_IN3:
    case ANM_EASE_OUT_IN4:
        return M_EaseOutIn(t + t, mode - ANM_EASE_OUT_IN2 + 2);
    case ANM_EASE_ZERO:
        return 0.0f;
    case ANM_EASE_ONE:
        return 1.0f;
    default:
        return t;
    }
}

// Advances the interpolator's timer and returns whether it reached its
// end, which stops it.
static bool M_InterpReachedEnd(
    FRAME_TIMER *const timer, int32_t *const end_time, const float speed)
{
    if (*end_time <= 0) {
        return false;
    }
    FrameTimer_Tick(timer, speed);
    if (timer->current < *end_time) {
        return false;
    }
    FrameTimer_Set(timer, *end_time);
    *end_time = 0;
    return true;
}

static void M_StepFloat(
    ANM_INTERP_FLOAT *const interp, const int32_t count, float *const out,
    const float speed)
{
    if (M_InterpReachedEnd(&interp->timer, &interp->end_time, speed)) {
        const float *const end =
            interp->mode == ANM_EASE_ADD ? interp->start : interp->goal;
        memcpy(out, end, (size_t)count * sizeof(float));
        return;
    }
    float h[4] = {};
    float rate = 0.0f;
    if (interp->mode == ANM_EASE_HERMITE) {
        const float t = interp->timer.elapsed / (float)interp->end_time;
        h[0] = (1.0f + 2.0f * t) * (t - 1.0f) * (t - 1.0f);
        h[1] = (3.0f - 2.0f * t) * t * t;
        h[2] = (1.0f - t) * (1.0f - t) * t;
        h[3] = (t - 1.0f) * t * t;
    } else {
        rate = Anm_Ease(
            interp->mode, interp->timer.elapsed, (float)interp->end_time);
    }
    for (int32_t i = 0; i < count; i++) {
        switch (interp->mode) {
        case ANM_EASE_ADD:
            interp->start[i] += interp->goal[i];
            out[i] = interp->start[i];
            break;
        case ANM_EASE_ACCELERATE:
            interp->start[i] += interp->velocity[i];
            interp->velocity[i] += interp->goal[i];
            out[i] = interp->start[i];
            break;
        case ANM_EASE_HERMITE:
            out[i] = interp->start[i] * h[0] + interp->goal[i] * h[1]
                + interp->control[i] * h[2] + interp->velocity[i] * h[3];
            break;
        default:
            out[i] =
                interp->start[i] + (interp->goal[i] - interp->start[i]) * rate;
            break;
        }
    }
}

// Steps an integer interpolator. A color's (three components) truncates
// each term, as the original's integer vector does; alpha's (one)
// truncates only the sum.
static void M_StepInt(
    ANM_INTERP_INT *const interp, const int32_t count, int32_t *const out,
    const float speed)
{
    if (M_InterpReachedEnd(&interp->timer, &interp->end_time, speed)) {
        const int32_t *const end =
            interp->mode == ANM_EASE_ADD ? interp->start : interp->goal;
        memcpy(out, end, (size_t)count * sizeof(int32_t));
        return;
    }
    const bool vector = count == 3;
    float h[4] = {};
    float rate = 0.0f;
    if (interp->mode == ANM_EASE_HERMITE) {
        const float t = interp->timer.elapsed / (float)interp->end_time;
        h[0] = (1.0f + 2.0f * t) * (t - 1.0f) * (t - 1.0f);
        h[1] = (3.0f - 2.0f * t) * t * t;
        h[2] = (1.0f - t) * (1.0f - t) * t;
        h[3] = (t - 1.0f) * t * t;
    } else {
        rate = Anm_Ease(
            interp->mode, interp->timer.elapsed, (float)interp->end_time);
    }
    for (int32_t i = 0; i < count; i++) {
        const int32_t start = interp->start[i];
        const int32_t goal = interp->goal[i];
        switch (interp->mode) {
        case ANM_EASE_ADD:
            interp->start[i] = M_Add(start, goal);
            out[i] = interp->start[i];
            break;
        case ANM_EASE_ACCELERATE:
            interp->start[i] = M_Add(start, interp->velocity[i]);
            interp->velocity[i] = M_Add(interp->velocity[i], goal);
            out[i] = interp->start[i];
            break;
        case ANM_EASE_HERMITE: {
            const float terms[4] = {
                (float)start * h[0],
                (float)goal * h[1],
                (float)interp->control[i] * h[2],
                (float)interp->velocity[i] * h[3],
            };
            if (vector) {
                out[i] = (int32_t)terms[0] + (int32_t)terms[1]
                    + (int32_t)terms[2] + (int32_t)terms[3];
            } else {
                out[i] = (int32_t)(terms[0] + terms[1] + terms[2] + terms[3]);
            }
            break;
        }
        default: {
            const float step = (float)(goal - start) * rate;
            out[i] =
                vector ? start + (int32_t)step : (int32_t)((float)start + step);
            break;
        }
        }
    }
}

static void M_StartFloat(
    ANM_INTERP_FLOAT *const interp, const int32_t end_time, const int32_t mode,
    const float *const start, const float *const goal, const int32_t count)
{
    interp->end_time = end_time;
    interp->mode = mode;
    memset(interp->control, 0, sizeof(interp->control));
    memset(interp->velocity, 0, sizeof(interp->velocity));
    memcpy(interp->start, start, (size_t)count * sizeof(float));
    memcpy(interp->goal, goal, (size_t)count * sizeof(float));
    FrameTimer_Reset(&interp->timer);
}

// Starts a color or alpha interpolator. Alpha2 keeps its tangents, as the
// original's does.
static void M_StartInt(
    ANM_INTERP_INT *const interp, const int32_t end_time, const int32_t mode,
    const int32_t *const start, const int32_t *const goal, const int32_t count,
    const bool keep_tangents)
{
    interp->end_time = end_time;
    interp->mode = mode;
    if (!keep_tangents) {
        memset(interp->control, 0, sizeof(interp->control));
        memset(interp->velocity, 0, sizeof(interp->velocity));
    }
    memcpy(interp->start, start, (size_t)count * sizeof(int32_t));
    memcpy(interp->goal, goal, (size_t)count * sizeof(int32_t));
    FrameTimer_Reset(&interp->timer);
}

static void M_GetRgb(const uint32_t color, int32_t *const rgb)
{
    rgb[0] = (int32_t)((color >> 16) & 0xff);
    rgb[1] = (int32_t)((color >> 8) & 0xff);
    rgb[2] = (int32_t)(color & 0xff);
}

static uint32_t M_WithRgb(
    const uint32_t color, const int32_t r, const int32_t g, const int32_t b)
{
    return (color & 0xff000000u) | ((uint32_t)r & 0xff) << 16
        | ((uint32_t)g & 0xff) << 8 | ((uint32_t)b & 0xff);
}

static uint32_t M_WithAlpha(const uint32_t color, const int32_t alpha)
{
    return (color & 0x00ffffffu) | ((uint32_t)alpha & 0xff) << 24;
}

static float M_ScrollWrap(float scroll)
{
    if (scroll >= 1.0f) {
        scroll -= 1.0f;
    } else if (scroll < 0.0f) {
        scroll += 1.0f;
    }
    return scroll;
}

// Finds the label of vm's pending interrupt and jumps to it. Returns false
// when the script has none.
static bool M_TakeInterrupt(ANM_VM *const vm)
{
    const ANM_SCRIPT *const script = vm->script;
    int32_t label = 0;
    int32_t fallback = -1;
    while (true) {
        const ANM_INSTR *const instr = &script->instrs[label];
        const bool is_label = instr->opcode == M_OP_LABEL;
        if (is_label && instr->args[0].i == vm->pending_interrupt) {
            break;
        }
        if (instr->opcode == M_OP_END || label + 1 >= script->count) {
            break;
        }
        if (is_label && instr->args[0].i == -1) {
            fallback = label;
        }
        label++;
    }
    vm->pending_interrupt = 0;
    vm->stopped = false;
    if (script->instrs[label].opcode != M_OP_LABEL) {
        if (fallback < 0) {
            return false;
        }
        label = fallback;
    }
    vm->interrupt_return_time = vm->time;
    vm->interrupt_return_pc = vm->pc;
    FrameTimer_Set(&vm->time, script->instrs[label].time);
    vm->pc = label + 1;
    vm->visible = true;
    return true;
}

typedef enum {
    M_NEXT, // goes on with the next instruction
    M_JUMPED, // goes on at the pc the instruction set
    M_WAIT, // ends the frame's instructions
    M_ENDED, // ends the script
} M_FLOW;

// Returns a float from -1 up to 1 from the game's generator, made the way
// the ring makes it: two steps, and the second's word as both halves.
static float M_RingF32Signed(void)
{
    Random_U16();
    const uint32_t word = Random_U16();
    const uint32_t value = (word << 16) | word;
    return (float)value * (1.0f / 2147483648.0f) - 1.0f;
}

// Moves the spokes of vm's ring by their drifts and scrolls its texture.
static void M_AdvanceRing(ANM_VM *const vm)
{
    ANM_RING *const ring = vm->ring;
    if (ring == nullptr) {
        return;
    }
    const VEC3 at = Vec3_Add(vm->pos, vm->pos_offset);
    ANM_VERTEX *const vertices = ring->vertices;
    vertices[0].pos = at;
    float angle = -MATH_PI;
    for (int32_t i = 0; i <= ANM_RING_SPOKES; i++) {
        ANM_VERTEX *const vertex = &vertices[i];
        vertex->u += ring->uv_speed;
        if (vertex->u < 0.0f) {
            for (int32_t j = 0; j < ANM_RING_SPOKES + 2; j++) {
                vertices[j].u += 1.0f;
            }
        }
        vertex->v += ring->uv_speed;
        if (vertex->v < 0.0f) {
            for (int32_t j = 0; j < ANM_RING_SPOKES + 2; j++) {
                vertices[j].v += 1.0f;
            }
        }
        if (i == 0) {
            vertex->color = vm->color;
            continue;
        }
        vertex->color = vm->color & 0x00ffffffu;
        ring->radii[i - 1] += ring->drifts[i - 1];
        X87_SinCosScale(
            angle, ring->radii[i - 1], &vertex->pos.x, &vertex->pos.y);
        // z keeps its last value, so it gains at.z every frame.
        vertex->pos = Vec3_Add(vertex->pos, at);
        angle += M_RING_STEP;
    }
    vertices[ANM_RING_SPOKES + 1] = vertices[1];
}

// Builds vm's ring: 3 draws from the game's generator, then 2 per spoke.
static void M_InitRing(ANM_VM *const vm)
{
    Mem_Free(vm->ring);
    ANM_RING *const ring = Mem_Alloc(sizeof(*ring));
    *ring = (ANM_RING) {};
    vm->ring = ring;
    vm->on_tick = M_AdvanceRing;
    ring->uv_speed = Random_F32Signed() * (1.0f / 120.0f);
    ring->unused_speed = Random_F32Signed() * (1.0f / 120.0f);
    const VEC3 at = Vec3_Add(vm->pos, vm->pos_offset);
    ANM_VERTEX *vertex = ring->vertices;
    *vertex = (ANM_VERTEX) { .pos = at, .w = 1.0f, .u = 0.5f, .v = 0.5f };
    vertex++;
    const float max_drift = 1.0f / 15.0f;
    float drift = Random_F32Signed() * max_drift;
    float angle = -MATH_PI;
    for (int32_t i = 0; i < ANM_RING_SPOKES; i++, vertex++) {
        if (angle >= MATH_PI) {
            angle -= MATH_TWO_PI;
        }
        float u = 0.0f;
        float v = 0.0f;
        X87_SinCosScale(angle, 0.5f, &u, &v);
        vertex->w = 1.0f;
        vertex->u = u + 0.5f;
        vertex->v = v + 0.5f;
        ring->radii[i] = M_RingF32Signed() * 8.0f + 80.0f;
        ring->drifts[i] = drift;
        drift += M_RingF32Signed() * (1.0f / 30.0f);
        if (drift < -max_drift) {
            drift = -max_drift;
        } else if (drift > max_drift) {
            drift = max_drift;
        }
        X87_SinCosScale(angle, ring->radii[i], &vertex->pos.x, &vertex->pos.y);
        vertex->pos.z = 0.0f;
        vertex->pos = Vec3_Add(vertex->pos, at);
        angle += M_RING_STEP;
    }
}

static M_FLOW M_Run(ANM_VM *const vm, ANM_INSTR *const instr, const float speed)
{
    switch (instr->opcode) {
    case M_OP_END:
    case M_OP_DELETE:
        vm->visible = false;
        return M_ENDED;
    case M_OP_STATIC:
        return M_ENDED;
    case M_OP_FULL_SPEED:
        vm->full_speed = (M_Int(vm, instr, 0) & 1) != 0;
        break;
    case M_OP_SPAWN_PRIMARY_BACK:
        Anm_SpawnChild(vm, ANM_SPAWN_PRIMARY_BACK, M_Int(vm, instr, 0));
        break;
    case M_OP_SPAWN_PRIMARY_FRONT:
        Anm_SpawnChild(vm, ANM_SPAWN_PRIMARY_FRONT, M_Int(vm, instr, 0));
        break;
    case M_OP_SPAWN_SECONDARY_BACK:
        Anm_SpawnChild(vm, ANM_SPAWN_SECONDARY_BACK, M_Int(vm, instr, 0));
        break;
    case M_OP_SPAWN_SECONDARY_FRONT:
        Anm_SpawnChild(vm, ANM_SPAWN_SECONDARY_FRONT, M_Int(vm, instr, 0));
        break;
    case M_OP_SPRITE:
        vm->visible = true;
        Anm_SetSprite(vm, M_Int(vm, instr, 0));
        vm->sprite_time = vm->time.current;
        break;
    case M_OP_SCALE:
        vm->scale_x = M_Float(vm, instr, 0);
        vm->scale_y = M_Float(vm, instr, 1);
        vm->scale_changed = true;
        break;
    case M_OP_ALPHA:
        vm->color = M_WithAlpha(vm->color, M_Int(vm, instr, 0));
        break;
    case M_OP_COLOR: {
        const int32_t r = M_Int(vm, instr, 0);
        const int32_t g = M_Int(vm, instr, 1);
        const int32_t b = M_Int(vm, instr, 2);
        vm->color = M_WithRgb(vm->color, r, g, b);
        break;
    }
    case M_OP_ALPHA2:
        vm->color2 = M_WithAlpha(vm->color2, M_Int(vm, instr, 0));
        break;
    case M_OP_COLOR2: {
        const int32_t r = M_Int(vm, instr, 0);
        const int32_t g = M_Int(vm, instr, 1);
        const int32_t b = M_Int(vm, instr, 2);
        vm->color2 = M_WithRgb(vm->color2, r, g, b);
        break;
    }
    case M_OP_JUMP:
        FrameTimer_Set(&vm->time, instr->args[1].i);
        vm->pc = instr->args[0].i;
        return M_JUMPED;
    case M_OP_LOOP: {
        int32_t *const counter = M_IntDest(vm, instr);
        *counter = M_Sub(*counter, 1);
        if (M_Int(vm, instr, 0) > 0) {
            FrameTimer_Set(&vm->time, instr->args[2].i);
            vm->pc = instr->args[1].i;
            return M_JUMPED;
        }
        break;
    }
    case M_OP_FLIP_X:
        vm->flip_x = !vm->flip_x;
        vm->scale_changed = true;
        vm->scale_x = -vm->scale_x;
        break;
    case M_OP_FLIP_Y:
        vm->flip_y = !vm->flip_y;
        vm->scale_changed = true;
        vm->scale_y = -vm->scale_y;
        break;
    case M_OP_ROTATION:
        vm->rotation.x = M_Float(vm, instr, 0);
        vm->rotation.y = M_Float(vm, instr, 1);
        vm->rotation.z = M_Float(vm, instr, 2);
        vm->rotation_changed = true;
        break;
    case M_OP_ROTATION_SPEED:
        vm->rotation_speed.x = M_Float(vm, instr, 0);
        vm->rotation_speed.y = M_Float(vm, instr, 1);
        vm->rotation_speed.z = M_Float(vm, instr, 2);
        vm->rotation_changed = true;
        break;
    case M_OP_SCALE_SPEED:
        vm->scale_speed_x = M_Float(vm, instr, 0);
        vm->scale_speed_y = M_Float(vm, instr, 1);
        break;
    case M_OP_FADE: {
        const int32_t end_time = M_Int(vm, instr, 1);
        const int32_t start = (int32_t)(vm->color >> 24);
        const int32_t goal = instr->args[0].i & 0xff;
        M_StartInt(
            &vm->alpha_interp, end_time, ANM_EASE_LINEAR, &start, &goal, 1,
            false);
        break;
    }
    case M_OP_BLEND:
        vm->blend_mode = (uint8_t)(instr->args[0].i & 3);
        break;
    case M_OP_POS: {
        VEC3 *const pos = vm->move_origin ? &vm->origin : &vm->pos;
        const float x = M_Float(vm, instr, 0);
        const float y = M_Float(vm, instr, 1);
        const float z = M_Float(vm, instr, 2);
        *pos = (VEC3) { x, y, z };
        break;
    }
    case M_OP_NOP:
    case M_OP_LABEL:
        break;
    case M_OP_WAIT:
        FrameTimer_Advance(&vm->time, -(float)M_Int(vm, instr, 0), speed);
        break;
    case M_OP_STOP_HIDDEN:
    case M_OP_STOP:
        if (instr->opcode == M_OP_STOP_HIDDEN) {
            vm->visible = false;
        }
        if (vm->pending_interrupt == 0) {
            vm->stopped = true;
            FrameTimer_Advance(&vm->time, -1.0f, speed);
            return M_WAIT;
        }
        if (!M_TakeInterrupt(vm)) {
            FrameTimer_Advance(&vm->time, -1.0f, speed);
            return M_WAIT;
        }
        return M_JUMPED;
    case M_OP_RETURN:
        vm->time = vm->interrupt_return_time;
        vm->pc = vm->interrupt_return_pc;
        return M_JUMPED;
    case M_OP_VISIBLE:
        vm->visible = (instr->args[0].i & 1) != 0;
        break;
    case M_OP_ANCHOR:
        vm->anchor_x = (uint8_t)(instr->args[0].i & 3);
        vm->anchor_y = (uint8_t)((instr->args[0].i >> 16) & 3);
        break;
    case M_OP_SCROLL_SPEED_U:
        vm->uv_scroll_speed_x = M_Float(vm, instr, 0);
        break;
    case M_OP_SCROLL_SPEED_V:
        vm->uv_scroll_speed_y = M_Float(vm, instr, 0);
        break;
    case M_OP_FLAG_11:
        vm->flag_11 = (instr->args[0].i & 1) != 0;
        break;
    case M_OP_FOLLOW_SCROLL:
        vm->follow_scroll = (instr->args[0].i & 1) != 0;
        break;
    case M_OP_POINT_FILTER:
        vm->point_filter = (instr->args[0].i & 1) != 0;
        break;
    case M_OP_EASE_POS: {
        const float start[3] = {
            vm->move_origin ? vm->origin.x : vm->pos.x,
            vm->move_origin ? vm->origin.y : vm->pos.y,
            vm->move_origin ? vm->origin.z : vm->pos.z,
        };
        const int32_t end_time = M_Int(vm, instr, 0);
        const float x = M_Float(vm, instr, 2);
        const float y = M_Float(vm, instr, 3);
        const float z = M_Float(vm, instr, 4);
        const float goal[3] = { x, y, z };
        M_StartFloat(
            &vm->pos_interp, end_time, instr->args[1].i, start, goal, 3);
        break;
    }
    case M_OP_EASE_COLOR:
    case M_OP_EASE_COLOR2: {
        const bool second = instr->opcode == M_OP_EASE_COLOR2;
        int32_t start[3] = {};
        M_GetRgb(second ? vm->color2 : vm->color, start);
        const int32_t r = M_Int(vm, instr, 2) & 0xff;
        const int32_t g = M_Int(vm, instr, 3) & 0xff;
        const int32_t b = M_Int(vm, instr, 4) & 0xff;
        const int32_t goal[3] = { r, g, b };
        const int32_t end_time = M_Int(vm, instr, 0);
        ANM_INTERP_INT *const interp =
            second ? &vm->color2_interp : &vm->color_interp;
        M_StartInt(
            interp, end_time, instr->args[1].i & 0xff, start, goal, 3, false);
        break;
    }
    case M_OP_EASE_ALPHA:
    case M_OP_EASE_ALPHA2: {
        const bool second = instr->opcode == M_OP_EASE_ALPHA2;
        const int32_t end_time = M_Int(vm, instr, 0);
        const int32_t start =
            (int32_t)((second ? vm->color2 : vm->color) >> 24);
        const int32_t goal = M_Int(vm, instr, 2) & 0xff;
        ANM_INTERP_INT *const interp =
            second ? &vm->alpha2_interp : &vm->alpha_interp;
        M_StartInt(
            interp, end_time, instr->args[1].i & 0xff, &start, &goal, 1,
            second);
        break;
    }
    case M_OP_EASE_ROTATION: {
        const float x = M_Float(vm, instr, 2);
        const float y = M_Float(vm, instr, 3);
        const float z = M_Float(vm, instr, 4);
        const float goal[3] = { x, y, z };
        const float start[3] = {
            vm->rotation.x,
            vm->rotation.y,
            vm->rotation.z,
        };
        const int32_t end_time = M_Int(vm, instr, 0);
        M_StartFloat(
            &vm->rotation_interp, end_time, instr->args[1].i, start, goal, 3);
        vm->rotation_changed = true;
        break;
    }
    case M_OP_EASE_SCALE: {
        const float x = M_Float(vm, instr, 2);
        const float y = M_Float(vm, instr, 3);
        const float goal[2] = { x, y };
        const int32_t end_time = M_Int(vm, instr, 0);
        const float start[2] = { vm->scale_x, vm->scale_y };
        M_StartFloat(
            &vm->scale_interp, end_time, instr->args[1].i & 0xff, start, goal,
            2);
        vm->scale_changed = true;
        break;
    }
    case M_OP_DRAW_MODE:
        vm->draw_mode = (uint8_t)(instr->args[0].i & 0xf);
        if (vm->draw_mode == ANM_DRAW_MODE_RING) {
            M_InitRing(vm);
        }
        break;
    case M_OP_BAKE_OFFSET:
        vm->pos = vm->pos_offset;
        vm->pos_offset = (VEC3) {};
        break;
    case M_OP_STRIP: {
        const int32_t count = M_Int(vm, instr, 0);
        vm->draw_mode = ANM_DRAW_MODE_STRIP;
        Mem_Free(vm->strip);
        vm->strip = count > 0
            ? Mem_AllocArr((size_t)count * 2, sizeof(ANM_VERTEX))
            : nullptr;
        break;
    }
    case M_OP_SET_INT: {
        const int32_t value = M_Int(vm, instr, 1);
        *M_IntDest(vm, instr) = value;
        break;
    }
    case M_OP_SET_FLOAT: {
        const float value = M_Float(vm, instr, 1);
        *M_FloatDest(vm, instr) = value;
        break;
    }
    case M_OP_ADD3_INT:
    case M_OP_SUB3_INT:
    case M_OP_MUL3_INT:
    case M_OP_DIV3_INT:
    case M_OP_MOD3_INT: {
        const int32_t a = M_Int(vm, instr, 1);
        const int32_t b = M_Int(vm, instr, 2);
        int32_t value = 0;
        switch (instr->opcode) {
        case M_OP_ADD3_INT:
            value = M_Add(a, b);
            break;
        case M_OP_SUB3_INT:
            value = M_Sub(a, b);
            break;
        case M_OP_MUL3_INT:
            value = M_Mul(a, b);
            break;
        case M_OP_DIV3_INT:
            value = b != 0 ? a / b : 0;
            break;
        default:
            value = b != 0 ? a % b : 0;
            break;
        }
        *M_IntDest(vm, instr) = value;
        break;
    }
    case M_OP_ADD3_FLOAT:
    case M_OP_SUB3_FLOAT:
    case M_OP_MUL3_FLOAT:
    case M_OP_DIV3_FLOAT: {
        const float a = M_Float(vm, instr, 1);
        const float b = M_Float(vm, instr, 2);
        float value = 0.0f;
        switch (instr->opcode) {
        case M_OP_ADD3_FLOAT:
            value = a + b;
            break;
        case M_OP_SUB3_FLOAT:
            value = a - b;
            break;
        case M_OP_MUL3_FLOAT:
            value = a * b;
            break;
        default:
            value = a / b;
            break;
        }
        *M_FloatDest(vm, instr) = value;
        break;
    }
    case M_OP_MOD3_FLOAT: {
        const float b = M_Float(vm, instr, 2);
        const float a = M_Float(vm, instr, 1);
        *M_FloatDest(vm, instr) = fmodf(a, b);
        break;
    }
    case M_OP_ADD_INT:
    case M_OP_SUB_INT:
    case M_OP_MUL_INT:
    case M_OP_DIV_INT:
    case M_OP_MOD_INT: {
        const int32_t b = M_Int(vm, instr, 1);
        int32_t *const dest = M_IntDest(vm, instr);
        switch (instr->opcode) {
        case M_OP_ADD_INT:
            *dest = M_Add(*dest, b);
            break;
        case M_OP_SUB_INT:
            *dest = M_Sub(*dest, b);
            break;
        case M_OP_MUL_INT:
            *dest = M_Mul(*dest, b);
            break;
        case M_OP_DIV_INT:
            *dest = b != 0 ? *dest / b : 0;
            break;
        default:
            *dest = b != 0 ? *dest % b : 0;
            break;
        }
        break;
    }
    case M_OP_ADD_FLOAT:
    case M_OP_SUB_FLOAT:
    case M_OP_MUL_FLOAT:
    case M_OP_DIV_FLOAT: {
        const float b = M_Float(vm, instr, 1);
        float *const dest = M_FloatDest(vm, instr);
        switch (instr->opcode) {
        case M_OP_ADD_FLOAT:
            *dest = *dest + b;
            break;
        case M_OP_SUB_FLOAT:
            *dest = *dest - b;
            break;
        case M_OP_MUL_FLOAT:
            *dest = *dest * b;
            break;
        default:
            *dest = *dest / b;
            break;
        }
        break;
    }
    case M_OP_MOD_FLOAT: {
        const float b = M_Float(vm, instr, 1);
        const float a = M_Float(vm, instr, 0);
        *M_FloatDest(vm, instr) = fmodf(a, b);
        break;
    }
    case M_OP_RAND_INT: {
        const uint32_t range = (uint32_t)M_Int(vm, instr, 1);
        uint32_t value = 0;
        if (vm->game_random) {
            value = Random_U32InRange(range);
        } else {
            value = Anm_EffectRandomU32InRange(range);
        }
        *M_IntDest(vm, instr) = (int32_t)value;
        break;
    }
    case M_OP_RAND_FLOAT: {
        const float range = M_Float(vm, instr, 1);
        *M_FloatDest(vm, instr) = range * M_RandomF32(vm);
        break;
    }
    case M_OP_SIN:
    case M_OP_COS:
    case M_OP_TAN:
    case M_OP_ACOS:
    case M_OP_ATAN: {
        const float x = M_Float(vm, instr, 1);
        float value = 0.0f;
        switch (instr->opcode) {
        case M_OP_SIN:
            value = X87_Sin(x);
            break;
        case M_OP_COS:
            value = X87_Cos(x);
            break;
        case M_OP_TAN:
            value = X87_Tan(x);
            break;
        case M_OP_ACOS:
            value = M_Acos(x);
            break;
        default:
            value = M_Atan(x);
            break;
        }
        *M_FloatDest(vm, instr) = value;
        break;
    }
    case M_OP_NORMALIZE_ANGLE: {
        const float angle = M_Float(vm, instr, 0);
        *M_FloatDest(vm, instr) = Angle_AddNormalizeWide(angle, 0.0f);
        break;
    }
    case M_OP_FLAG_28:
        vm->flag_28 = (instr->args[0].i & 1) != 0;
        break;
    case M_OP_LAYER:
        vm->layer = instr->args[0].i & 0xff;
        break;
    case M_OP_USE_COLOR2:
        vm->use_color2 = (instr->args[0].i & 1) != 0;
        break;
    case M_OP_FLAG_27:
        vm->flag_27 = (instr->args[0].i & 1) != 0;
        break;
    case M_OP_RANDOM_SOURCE:
        // The original's flag 0x40000000: set, the VM draws effect values.
        vm->game_random = (instr->args[0].i & 1) == 0;
        break;
    default:
        if (instr->opcode >= M_OP_JUMP_EQ_INT
            && instr->opcode <= M_OP_JUMP_GE_FLOAT && M_Compare(vm, instr)) {
            FrameTimer_Set(&vm->time, instr->args[3].i);
            vm->pc = instr->args[2].i;
            return M_JUMPED;
        }
        break;
    }
    return M_NEXT;
}

// Builds the strip's vertices around pos + offset: two at each angle, the
// last pair repeating the first at the final v to close the seam.
static void M_BuildStrip(ANM_VM *const vm)
{
    const int32_t count = vm->int_vars[0];
    if (vm->strip == nullptr || vm->sprite_data == nullptr || count < 2) {
        return;
    }
    const VEC3 center = {
        vm->pos_offset.x + vm->pos.x,
        vm->pos_offset.y + vm->pos.y,
        vm->pos_offset.z + vm->pos.z,
    };
    const float angle_step = MATH_TWO_PI / (float)(count - 1);
    const float v_step = (float)vm->int_vars[1] / (float)(count - 1);
    const float radii[2] = {
        vm->scale_x * 0.5f + vm->scale_y,
        vm->scale_y - vm->scale_x * 0.5f,
    };
    const float us[2] = { vm->sprite_data->u0, vm->sprite_data->u1 };
    ANM_VERTEX *vertex = vm->strip;
    float angle = vm->rotation.z;
    float v = 0.0f;
    for (int32_t i = 0; i < count - 1; i++) {
        for (int32_t side = 0; side < 2; side++) {
            vertex->w = 1.0f;
            vertex->color = vm->color;
            vertex->u = us[side] + vm->uv_scroll_x;
            vertex->v = v + vm->uv_scroll_y;
            X87_SinCosScale(angle, radii[side], &vertex->pos.x, &vertex->pos.y);
            vertex->pos.x += center.x;
            vertex->pos.y += center.y;
            vertex->pos.z = center.z;
            vertex++;
        }
        v += v_step;
        angle = Angle_AddNormalizeWide(angle, angle_step);
    }
    vertex[0] = vm->strip[0];
    vertex[0].v = v + vm->uv_scroll_y;
    vertex[1] = vm->strip[1];
    vertex[1].v = v + vm->uv_scroll_y;
}

static void M_Animate(ANM_VM *const vm, const float speed)
{
    if (vm->rotation_speed.x != 0.0f) {
        const float add = speed * vm->rotation_speed.x;
        vm->rotation.x = Angle_AddNormalizeWide(vm->rotation.x, add);
        vm->rotation_changed = true;
    }
    if (vm->rotation_speed.y != 0.0f) {
        const float add = speed * vm->rotation_speed.y;
        vm->rotation.y = Angle_AddNormalizeWide(vm->rotation.y, add);
        vm->rotation_changed = true;
    }
    if (vm->rotation_speed.z != 0.0f) {
        const float add = speed * vm->rotation_speed.z;
        vm->rotation.z = Angle_AddNormalizeWide(vm->rotation.z, add);
        vm->rotation_changed = true;
    }
    if (vm->scale_speed_y != 0.0f) {
        vm->scale_y += speed * vm->scale_speed_y;
        vm->scale_changed = true;
    }
    if (vm->scale_speed_x != 0.0f) {
        vm->scale_x += speed * vm->scale_speed_x;
        vm->scale_changed = true;
        vm->rotation_changed = true;
    }
    vm->uv_scroll_x =
        M_ScrollWrap(vm->uv_scroll_x + speed * vm->uv_scroll_speed_x);
    vm->uv_scroll_y =
        M_ScrollWrap(vm->uv_scroll_y + speed * vm->uv_scroll_speed_y);
    if (vm->follow_scroll) {
        vm->pos_offset.x += m_StageView.scroll_step.x;
        vm->pos_offset.y += m_StageView.scroll_step.y;
        vm->pos_offset.z += m_StageView.scroll_step.z;
    }
    if (vm->pos_interp.end_time != 0) {
        VEC3 *const pos = vm->move_origin ? &vm->origin : &vm->pos;
        M_StepFloat(&vm->pos_interp, 3, &pos->x, speed);
    }
    if (vm->color_interp.end_time != 0) {
        int32_t rgb[3] = {};
        M_StepInt(&vm->color_interp, 3, rgb, speed);
        vm->color = M_WithRgb(vm->color, rgb[0], rgb[1], rgb[2]);
    }
    if (vm->alpha_interp.end_time != 0) {
        int32_t alpha = 0;
        M_StepInt(&vm->alpha_interp, 1, &alpha, speed);
        vm->color = M_WithAlpha(vm->color, alpha);
    }
    if (vm->scale_interp.end_time != 0) {
        float scale[2] = {};
        M_StepFloat(&vm->scale_interp, 2, scale, speed);
        vm->scale_x = scale[0];
        vm->scale_y = scale[1];
        vm->scale_changed = true;
    }
    if (vm->rotation_interp.end_time != 0) {
        M_StepFloat(&vm->rotation_interp, 3, &vm->rotation.x, speed);
        vm->rotation_changed = true;
    }
    if (vm->color2_interp.end_time != 0) {
        int32_t rgb[3] = {};
        M_StepInt(&vm->color2_interp, 3, rgb, speed);
        vm->color2 = M_WithRgb(vm->color2, rgb[0], rgb[1], rgb[2]);
    }
    if (vm->alpha2_interp.end_time != 0) {
        int32_t alpha = 0;
        M_StepInt(&vm->alpha2_interp, 1, &alpha, speed);
        vm->color2 = M_WithAlpha(vm->color2, alpha);
    }
    if (vm->draw_mode == ANM_DRAW_MODE_STRIP) {
        M_BuildStrip(vm);
    }
}

bool Anm_Step(ANM_VM *const vm)
{
    if (vm->script == nullptr || vm->pc < 0) {
        return true;
    }
    if (vm->paused) {
        return false;
    }
    // A full-speed VM runs everything it starts in its step at full speed
    // too, as the original sets the game's speed for the whole step.
    const float saved_speed = m_ForcedSpeed;
    if (vm->full_speed) {
        m_ForcedSpeed = 1.0f;
    }
    const float speed =
        m_ForcedSpeed != 0.0f ? m_ForcedSpeed : GameTime_GetSpeed();
    bool waiting = false;
    if (vm->pending_interrupt != 0 && !M_TakeInterrupt(vm)) {
        FrameTimer_Advance(&vm->time, -1.0f, speed);
        waiting = true;
    }
    while (!waiting && vm->script->instrs[vm->pc].time <= vm->time.current) {
        ANM_INSTR *const instr = &vm->script->instrs[vm->pc];
        const M_FLOW flow = M_Run(vm, instr, speed);
        if (flow == M_ENDED) {
            vm->pc = -1;
            m_ForcedSpeed = saved_speed;
            return true;
        }
        if (flow == M_WAIT) {
            waiting = true;
        } else if (flow == M_NEXT) {
            vm->pc++;
        }
    }
    M_Animate(vm, speed);
    FrameTimer_Tick(&vm->time, speed);
    m_ForcedSpeed = saved_speed;
    return false;
}

void Anm_EasePos(
    ANM_VM *const vm, const int32_t end_time, const ANM_EASE mode,
    const VEC3 goal)
{
    const float start[3] = { vm->pos.x, vm->pos.y, vm->pos.z };
    const float to[3] = { goal.x, goal.y, goal.z };
    M_StartFloat(&vm->pos_interp, end_time, (int32_t)mode, start, to, 3);
}

void Anm_EaseScale(
    ANM_VM *const vm, const int32_t end_time, const ANM_EASE mode,
    const float start[2], const float goal[2])
{
    vm->scale_x = start[0];
    vm->scale_y = start[1];
    M_StartFloat(&vm->scale_interp, end_time, (int32_t)mode, start, goal, 2);
    vm->scale_changed = true;
}

void Anm_StartInterp(
    ANM_INTERP_FLOAT *const interp, const int32_t end_time, const ANM_EASE mode,
    const float *const start, const float *const goal, const int32_t count)
{
    M_StartFloat(interp, end_time, (int32_t)mode, start, goal, count);
}

void Anm_StepInterp(
    ANM_INTERP_FLOAT *const interp, const int32_t count, float *const out,
    const float speed)
{
    M_StepFloat(interp, count, out, speed);
}
