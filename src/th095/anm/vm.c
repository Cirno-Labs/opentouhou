#include "th095/anm/vm.h"

#include "th095/game_time.h"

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
    M_OP_NO_DEPTH_WRITE = 73,
    M_OP_FLAG_13 = 74,
    M_OP_WAIT = 75,
    M_OP_COLOR2 = 76,
    M_OP_ALPHA2 = 77,
    M_OP_EASE_COLOR2 = 78,
    M_OP_EASE_ALPHA2 = 79,
    M_OP_USE_COLOR2 = 80,
    M_OP_RETURN = 81,
    M_OP_FOLLOW_HEADING = 82,
    M_OP_BAKE_OFFSET = 83,
    M_OP_STRIP = 84,
    M_OP_IGNORE_PHOTO_HOLD = 85,
    M_OP_FULL_SPEED = 86,
    M_OP_RANDOM_SOURCE = 87,
} M_OP;

typedef enum {
    M_VAR_INT0 = 10000,
    M_VAR_INT3 = 10003,
    M_VAR_FLOAT0 = 10004,
    M_VAR_FLOAT3 = 10007,
    M_VAR_INT4 = 10008,
    M_VAR_INT5 = 10009,
    M_VAR_RANDOM_ANGLE = 10010,
    M_VAR_RANDOM = 10011,
    M_VAR_RANDOM_SIGNED = 10012,
    M_VAR_POS_X = 10013,
    M_VAR_POS_Z = 10015,
} M_VAR;

// An interrupt label that takes any interrupt without a label of its own.
#define M_ANY_INTERRUPT (-1)

#define M_RING_UV_DRIFT (1.0f / 120.0f)
#define M_RING_RADIUS 80.0f
#define M_RING_RADIUS_SCATTER 8.0f
#define M_RING_DRIFT_STEP (1.0f / 30.0f)
#define M_RING_DRIFT_LIMIT (1.0f / 15.0f)

static RANDOM_STATE m_EffectRandom;

const RANDOM_STATE *const g_EffectRandom = &m_EffectRandom;

static float M_RandomF32(const ANM_VM *const vm)
{
    return vm->effect_random ? RandomState_F32(&m_EffectRandom) : Random_F32();
}

static float M_RandomF32Signed(const ANM_VM *const vm)
{
    if (vm->effect_random) {
        return RandomState_F32Signed(&m_EffectRandom);
    }
    return Random_F32Signed();
}

static void M_Clear(ANM_VM *const vm)
{
    Mem_Free(vm->strip);
    Mem_Free(vm->ring);
    memset(vm, 0, sizeof(*vm));
    vm->file = -1;
    vm->sprite = -1;
    vm->pc = -1;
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

static float M_FloatValue(const ANM_VM *const vm, const float value)
{
    const int32_t var = X87_Ftol(value);
    if (var >= M_VAR_INT0 && var <= M_VAR_INT3) {
        return (float)vm->int_vars[var - M_VAR_INT0];
    }
    if (var >= M_VAR_FLOAT0 && var <= M_VAR_FLOAT3) {
        return vm->float_vars[var - M_VAR_FLOAT0];
    }
    if (var == M_VAR_INT4 || var == M_VAR_INT5) {
        return (float)vm->int_vars[var - M_VAR_INT4 + 4];
    }
    switch (var) {
    case M_VAR_RANDOM:
        return M_RandomF32(vm);
    case M_VAR_RANDOM_SIGNED:
        return M_RandomF32Signed(vm);
    case M_VAR_RANDOM_ANGLE:
        return M_RandomF32Signed(vm) * MATH_PI;
    case M_VAR_POS_X:
        return vm->pos.x;
    case M_VAR_POS_X + 1:
        return vm->pos.y;
    case M_VAR_POS_Z:
        return vm->pos.z;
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

// Returns where arg n writes to: a variable, or the argument itself.
static int32_t *M_IntDest(
    ANM_VM *const vm, ANM_INSTR *const instr, const int32_t n)
{
    int32_t *const arg = &instr->args[n].i;
    if (!M_IsVar(instr, n)) {
        return arg;
    }
    if (*arg >= M_VAR_INT0 && *arg <= M_VAR_INT3) {
        return &vm->int_vars[*arg - M_VAR_INT0];
    }
    if (*arg == M_VAR_INT4 || *arg == M_VAR_INT5) {
        return &vm->int_vars[*arg - M_VAR_INT4 + 4];
    }
    return arg;
}

static float *M_FloatDest(
    ANM_VM *const vm, ANM_INSTR *const instr, const int32_t n)
{
    float *const arg = &instr->args[n].f;
    if (!M_IsVar(instr, n)) {
        return arg;
    }
    const int32_t var = X87_Ftol(*arg);
    if (var >= M_VAR_FLOAT0 && var <= M_VAR_FLOAT3) {
        return &vm->float_vars[var - M_VAR_FLOAT0];
    }
    if (var >= M_VAR_POS_X && var <= M_VAR_POS_Z) {
        return &(&vm->pos.x)[var - M_VAR_POS_X];
    }
    return arg;
}

static int32_t M_Wrap(const int64_t value)
{
    return (int32_t)(uint32_t)value;
}

static float M_Acos(const float x)
{
    return X87_Atan2(X87_Sqrt(1.0f - x * x), x);
}

static float M_Atan(const float x)
{
    return X87_Atan2(x, 1.0f);
}

static bool M_Compare(const ANM_VM *const vm, const ANM_INSTR *const instr)
{
    const int16_t op = instr->opcode;
    if ((op - M_OP_JUMP_EQ_INT) % 2 == 0) {
        const int32_t a = M_Int(vm, instr, 0);
        const int32_t b = M_Int(vm, instr, 1);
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
    const float a = M_Float(vm, instr, 0);
    const float b = M_Float(vm, instr, 1);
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

static uint32_t M_WithRgb(
    const uint32_t color, const int32_t r, const int32_t g, const int32_t b)
{
    return (color & 0xff000000u) | ((uint32_t)(r & 0xff) << 16)
        | ((uint32_t)(g & 0xff) << 8) | (uint32_t)(b & 0xff);
}

static uint32_t M_WithAlpha(const uint32_t color, const int32_t alpha)
{
    return (color & 0x00ffffffu) | ((uint32_t)(alpha & 0xff) << 24);
}

static int32_t M_Channel(const uint32_t color, const int32_t shift)
{
    return (int32_t)((color >> shift) & 0xff);
}

// Moves a channel from start to goal by t, truncated to a byte.
static int32_t M_LerpChannel(
    const uint32_t start, const uint32_t goal, const int32_t shift,
    const float t)
{
    const float from = (float)M_Channel(start, shift);
    const float to = (float)M_Channel(goal, shift);
    return X87_Ftol(t * (to - from) + from);
}

static uint32_t M_LerpRgb(
    const uint32_t color, const uint32_t start, const uint32_t goal,
    const float t)
{
    return M_WithRgb(
        color, M_LerpChannel(start, goal, 16, t),
        M_LerpChannel(start, goal, 8, t), M_LerpChannel(start, goal, 0, t));
}

static uint32_t M_LerpAlpha(
    const uint32_t color, const uint32_t start, const uint32_t goal,
    const float t)
{
    return M_WithAlpha(color, M_LerpChannel(start, goal, 24, t));
}

static float M_Lerp(const float start, const float goal, const float t)
{
    return (goal - start) * t + start;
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

static void M_StartInterp(
    ANM_VM *const vm, const ANM_INSTR *const instr, const ANM_INTERP interp)
{
    FrameTimer_Set(&vm->interp_time[interp], 0);
    FrameTimer_Set(&vm->interp_end[interp], M_Int(vm, instr, 0));
    vm->interp_mode[interp] = (uint8_t)instr->args[1].i;
}

static VEC3 M_FloatVec3(
    const ANM_VM *const vm, const ANM_INSTR *const instr, const int32_t n)
{
    return (VEC3) {
        M_Float(vm, instr, n),
        M_Float(vm, instr, n + 1),
        M_Float(vm, instr, n + 2),
    };
}

static void M_InitRing(ANM_VM *const vm)
{
    Mem_Free(vm->ring);
    vm->ring = Mem_AllocZ(sizeof(ANM_RING));
    ANM_RING *const ring = vm->ring;
    ring->uv_speed_x = Random_F32Signed() * M_RING_UV_DRIFT;
    ring->uv_speed_y = Random_F32Signed() * M_RING_UV_DRIFT;
    const VEC3 center = Vec3_Add(vm->pos, vm->pos_offset);
    ring->vertices[0].pos = center;
    ring->vertices[0].w = 1.0f;
    ring->vertices[0].u = 0.5f;
    ring->vertices[0].v = 0.5f;
    float angle = -MATH_PI;
    float drift = Random_F32Signed() * M_RING_DRIFT_LIMIT;
    for (int32_t i = 1; i <= ANM_RING_SPOKES; i++) {
        if (angle >= MATH_PI) {
            angle -= MATH_TWO_PI;
        }
        ANM_VERTEX *const vertex = &ring->vertices[i];
        vertex->w = 1.0f;
        float x;
        float y;
        X87_SinCosScale(angle, 0.5f, &x, &y);
        vertex->u = x + 0.5f;
        vertex->v = y + 0.5f;
        ring->radii[i] =
            Random_F32Signed() * M_RING_RADIUS_SCATTER + M_RING_RADIUS;
        ring->drifts[i] = drift;
        drift += Random_F32Signed() * M_RING_DRIFT_STEP;
        drift = Math_Clamp(drift, -M_RING_DRIFT_LIMIT, M_RING_DRIFT_LIMIT);
        X87_SinCosScale(angle, ring->radii[i], &x, &y);
        vertex->pos = Vec3_Add((VEC3) { x, y, 0.0f }, center);
        angle += MATH_TWO_PI / ANM_RING_SPOKES;
    }
}

// Wraps the fan's u, or its v, up by 1 everywhere once vertex's is below 0.
static void M_ScrollRing(ANM_RING *const ring, ANM_VERTEX *const vertex)
{
    // The original adds the u speed to v too.
    vertex->u += ring->uv_speed_x;
    if (vertex->u < 0.0f) {
        for (int32_t i = 0; i < ANM_RING_SPOKES + 2; i++) {
            ring->vertices[i].u += 1.0f;
        }
    }
    vertex->v += ring->uv_speed_x;
    if (vertex->v < 0.0f) {
        for (int32_t i = 0; i < ANM_RING_SPOKES + 2; i++) {
            ring->vertices[i].v += 1.0f;
        }
    }
}

static void M_AdvanceRing(ANM_VM *const vm)
{
    ANM_RING *const ring = vm->ring;
    const VEC3 center = Vec3_Add(vm->pos, vm->pos_offset);
    ring->vertices[0].pos = center;
    M_ScrollRing(ring, &ring->vertices[0]);
    ring->vertices[0].color = vm->color;
    float angle = -MATH_PI;
    for (int32_t i = 1; i <= ANM_RING_SPOKES; i++) {
        ANM_VERTEX *const vertex = &ring->vertices[i];
        M_ScrollRing(ring, vertex);
        vertex->color = vm->color & 0x00ffffffu;
        ring->radii[i] += ring->drifts[i];
        float x;
        float y;
        X87_SinCosScale(angle, ring->radii[i], &x, &y);
        vertex->pos = Vec3_Add((VEC3) { x, y, 0.0f }, center);
        angle += MATH_TWO_PI / ANM_RING_SPOKES;
    }
    ring->vertices[ANM_RING_SPOKES + 1] = ring->vertices[1];
}

// Builds the band of ANM_DRAW_MODE_STRIP: int_vars[0] pairs of vertices
// around the VM's position, the last pair closing the band.
static void M_BuildStrip(ANM_VM *const vm)
{
    const int32_t count = vm->int_vars[0];
    if (vm->strip == nullptr || count < 2 || vm->sprite_data == nullptr) {
        return;
    }
    const float step = MATH_TWO_PI / (float)(count - 1);
    const float v_step = (float)vm->int_vars[1] / (float)(count - 1);
    const VEC3 center = Vec3_Add(vm->pos, vm->pos_offset);
    const float radii[2] = {
        vm->scale_x * 0.5f + vm->scale_y,
        vm->scale_y - vm->scale_x * 0.5f,
    };
    const float us[2] = { vm->sprite_data->u0, vm->sprite_data->u1 };
    float angle = vm->rotation.z;
    float v = 0.0f;
    ANM_VERTEX *vertex = vm->strip;
    for (int32_t i = 0; i < count - 1; i++) {
        for (int32_t side = 0; side < 2; side++) {
            vertex->w = 1.0f;
            vertex->color = vm->color;
            vertex->u = us[side] + vm->uv_scroll_x;
            vertex->v = v + vm->uv_scroll_y;
            float x;
            float y;
            X87_SinCosScale(angle, radii[side], &x, &y);
            vertex->pos = Vec3_Add((VEC3) { x, y, 0.0f }, center);
            vertex++;
        }
        v += v_step;
        angle = Angle_AddNormalizeWide(angle, step);
    }
    vertex[0] = vm->strip[0];
    vertex[1] = vm->strip[1];
    vertex[0].v = v + vm->uv_scroll_y;
}

// Returns how far an interpolation in mode is, from 0 to 1, given how far
// its time is, from 0 to 1.
static float M_Ease(const int32_t mode, float t)
{
    switch (mode) {
    case ANM_EASE_IN2:
        return t * t;
    case ANM_EASE_IN3:
        return t * t * t;
    case ANM_EASE_IN4:
        t = t * t;
        return t * t;
    case ANM_EASE_OUT2:
        t = 1.0f - t;
        return 1.0f - t * t;
    case ANM_EASE_OUT3:
        t = 1.0f - t;
        return 1.0f - t * t * t;
    case ANM_EASE_OUT4:
        t = 1.0f - t;
        t = t * t;
        return 1.0f - t * t;
    default:
        return t;
    }
}

// Runs the interpolations for one frame at speed.
static void M_StepInterps(ANM_VM *const vm, const float speed)
{
    for (int32_t i = 0; i < ANM_INTERP_COUNT; i++) {
        if (vm->interp_end[i].current <= 0) {
            continue;
        }
        FrameTimer_Tick(&vm->interp_time[i], speed);
        float t = 1.0f;
        if (vm->interp_time[i].current >= vm->interp_end[i].current) {
            FrameTimer_Set(&vm->interp_end[i], 0);
        } else {
            t = vm->interp_time[i].elapsed / vm->interp_end[i].elapsed;
        }
        t = M_Ease(vm->interp_mode[i], t);
        switch ((ANM_INTERP)i) {
        case ANM_INTERP_POS: {
            VEC3 *const pos = vm->move_origin ? &vm->origin : &vm->pos;
            pos->x = M_Lerp(vm->pos_start.x, vm->pos_goal.x, t);
            pos->y = M_Lerp(vm->pos_start.y, vm->pos_goal.y, t);
            pos->z = M_Lerp(vm->pos_start.z, vm->pos_goal.z, t);
            break;
        }
        case ANM_INTERP_COLOR:
            vm->color =
                M_LerpRgb(vm->color, vm->color_start, vm->color_goal, t);
            break;
        case ANM_INTERP_ALPHA:
            vm->color =
                M_LerpAlpha(vm->color, vm->color_start, vm->color_goal, t);
            break;
        case ANM_INTERP_COLOR2:
            vm->color2 =
                M_LerpRgb(vm->color2, vm->color2_start, vm->color2_goal, t);
            break;
        case ANM_INTERP_ALPHA2:
            vm->color2 =
                M_LerpAlpha(vm->color2, vm->color2_start, vm->color2_goal, t);
            break;
        case ANM_INTERP_ROTATION: {
            const VEC3 *const start = &vm->rotation_start;
            const VEC3 *const goal = &vm->rotation_goal;
            vm->rotation.x =
                Angle_AddNormalizeWide((goal->x - start->x) * t, start->x);
            vm->rotation.y =
                Angle_AddNormalizeWide((goal->y - start->y) * t, start->y);
            vm->rotation.z =
                Angle_AddNormalizeWide((goal->z - start->z) * t, start->z);
            vm->rotation_changed = true;
            break;
        }
        case ANM_INTERP_SCALE:
            vm->scale_x = M_Lerp(vm->scale_start[0], vm->scale_goal[0], t);
            vm->scale_y = M_Lerp(vm->scale_start[1], vm->scale_goal[1], t);
            vm->scale_changed = true;
            break;
        default:
            break;
        }
    }
}

// Advances what moves on its own every frame: rotations, interpolations,
// scale, scroll and the generated vertices.
static void M_Animate(ANM_VM *const vm, const float speed)
{
    float *const rotation = &vm->rotation.x;
    const float *const rotation_speed = &vm->rotation_speed.x;
    for (int32_t i = 0; i < 3; i++) {
        if (rotation_speed[i] != 0.0f) {
            rotation[i] =
                Angle_AddNormalizeWide(rotation[i], speed * rotation_speed[i]);
            vm->rotation_changed = true;
        }
    }
    M_StepInterps(vm, speed);
    if (vm->scale_speed_y != 0.0f) {
        vm->scale_y += speed * vm->scale_speed_y;
        vm->scale_changed = true;
    }
    if (vm->scale_speed_x != 0.0f) {
        vm->scale_x += speed * vm->scale_speed_x;
        vm->scale_changed = true;
        vm->rotation_changed = true;
    }
    vm->uv_scroll_x = M_ScrollWrap(vm->uv_scroll_x + vm->uv_scroll_speed_x);
    vm->uv_scroll_y = M_ScrollWrap(vm->uv_scroll_y + vm->uv_scroll_speed_y);
    if (vm->draw_mode == ANM_DRAW_MODE_STRIP) {
        M_BuildStrip(vm);
    }
    if (vm->ring != nullptr && vm->draw_mode == ANM_DRAW_MODE_RING) {
        M_AdvanceRing(vm);
    }
    if (vm->on_step != nullptr) {
        vm->on_step(vm);
    }
}

// Jumps to the label of the pending interrupt, or to the label that takes
// any, and clears the interrupt. Returns false when the script has
// neither.
static bool M_TakeInterrupt(ANM_VM *const vm)
{
    const ANM_SCRIPT *const script = vm->script;
    int32_t any = -1;
    int32_t found = -1;
    for (int32_t i = 0; i < script->count; i++) {
        const ANM_INSTR *const instr = &script->instrs[i];
        if (instr->opcode == M_OP_END) {
            break;
        }
        if (instr->opcode != M_OP_LABEL) {
            continue;
        }
        if (instr->args[0].i == vm->pending_interrupt) {
            found = i;
            break;
        }
        if (instr->args[0].i == M_ANY_INTERRUPT) {
            any = i;
        }
    }
    vm->pending_interrupt = 0;
    vm->stopped = false;
    if (found < 0) {
        found = any;
    }
    if (found < 0) {
        return false;
    }
    vm->interrupt_return_time = vm->time;
    vm->interrupt_return_pc = vm->pc;
    vm->pc = found + 1;
    FrameTimer_Set(&vm->time, script->instrs[vm->pc].time);
    vm->visible = true;
    return true;
}

typedef enum {
    M_NEXT, // go on to the next instruction
    M_GOTO, // pc was set; go on from there
    M_PAUSE, // end the frame's instructions
    M_ENDED, // the script ended
} M_FLOW;

static void M_Jump(ANM_VM *const vm, const int32_t pc, const int32_t time)
{
    vm->pc = pc;
    FrameTimer_Set(&vm->time, time);
}

static M_FLOW M_RunArith(ANM_VM *const vm, ANM_INSTR *const instr)
{
    const int16_t op = instr->opcode;
    if (op == M_OP_SET_INT) {
        const int32_t value = M_Int(vm, instr, 1);
        *M_IntDest(vm, instr, 0) = value;
        return M_NEXT;
    }
    if (op == M_OP_SET_FLOAT) {
        const float value = M_Float(vm, instr, 1);
        *M_FloatDest(vm, instr, 0) = value;
        return M_NEXT;
    }
    const bool three = op >= M_OP_ADD3_INT;
    const bool is_float = (op - M_OP_ADD_INT) % 2 != 0;
    const int32_t kind = (op - (three ? M_OP_ADD3_INT : M_OP_ADD_INT)) / 2;
    if (is_float) {
        float *const dest = M_FloatDest(vm, instr, 0);
        const float a = three ? M_Float(vm, instr, 1) : *dest;
        const float b = M_Float(vm, instr, three ? 2 : 1);
        // The two-operand modulo reads its first operand as a value, not
        // through its destination.
        const float mod_a = three ? a : M_Float(vm, instr, 0);
        const float results[] = { a + b, a - b, a * b, a / b, fmodf(mod_a, b) };
        *dest = results[kind];
        return M_NEXT;
    }
    int32_t *const dest = M_IntDest(vm, instr, 0);
    const int32_t a = three ? M_Int(vm, instr, 1) : *dest;
    const int32_t b = M_Int(vm, instr, three ? 2 : 1);
    switch (kind) {
    case 0:
        *dest = M_Wrap((int64_t)a + b);
        break;
    case 1:
        *dest = M_Wrap((int64_t)a - b);
        break;
    case 2:
        *dest = M_Wrap((int64_t)a * b);
        break;
    case 3:
        *dest = b != 0 ? a / b : 0;
        break;
    default:
        *dest = b != 0 ? a % b : 0;
        break;
    }
    return M_NEXT;
}

static M_FLOW M_RunMath(ANM_VM *const vm, ANM_INSTR *const instr)
{
    switch (instr->opcode) {
    case M_OP_RAND_INT: {
        const uint32_t range = (uint32_t)M_Int(vm, instr, 1);
        const uint32_t value = vm->effect_random
            ? RandomState_U32InRange(&m_EffectRandom, range)
            : Random_U32InRange(range);
        *M_IntDest(vm, instr, 0) = (int32_t)value;
        break;
    }
    case M_OP_RAND_FLOAT: {
        const float range = M_Float(vm, instr, 1);
        const float value = vm->effect_random
            ? RandomState_F32InRange(&m_EffectRandom, range)
            : Random_F32InRange(range);
        *M_FloatDest(vm, instr, 0) = value;
        break;
    }
    case M_OP_NORMALIZE_ANGLE: {
        const float value = Angle_AddNormalizeWide(M_Float(vm, instr, 0), 0.0f);
        *M_FloatDest(vm, instr, 0) = value;
        break;
    }
    default: {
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
        *M_FloatDest(vm, instr, 0) = value;
        break;
    }
    }
    return M_NEXT;
}

static M_FLOW M_RunEase(ANM_VM *const vm, ANM_INSTR *const instr)
{
    switch (instr->opcode) {
    case M_OP_FADE:
        vm->color_start =
            M_WithAlpha(vm->color_start, M_Channel(vm->color, 24));
        vm->color_goal = M_WithAlpha(vm->color_goal, instr->args[0].i);
        FrameTimer_Set(&vm->interp_time[ANM_INTERP_ALPHA], 0);
        FrameTimer_Set(&vm->interp_end[ANM_INTERP_ALPHA], M_Int(vm, instr, 1));
        vm->interp_mode[ANM_INTERP_ALPHA] = ANM_EASE_LINEAR;
        break;
    case M_OP_EASE_POS:
        M_StartInterp(vm, instr, ANM_INTERP_POS);
        vm->pos_start = vm->move_origin ? vm->origin : vm->pos;
        vm->pos_goal = M_FloatVec3(vm, instr, 2);
        break;
    case M_OP_EASE_COLOR:
    case M_OP_EASE_COLOR2: {
        const bool second = instr->opcode == M_OP_EASE_COLOR2;
        M_StartInterp(vm, instr, second ? ANM_INTERP_COLOR2 : ANM_INTERP_COLOR);
        uint32_t *const start = second ? &vm->color2_start : &vm->color_start;
        uint32_t *const goal = second ? &vm->color2_goal : &vm->color_goal;
        *start = M_WithRgb(
            *start, M_Channel(second ? vm->color2 : vm->color, 16),
            M_Channel(second ? vm->color2 : vm->color, 8),
            M_Channel(second ? vm->color2 : vm->color, 0));
        *goal = M_WithRgb(
            *goal, M_Int(vm, instr, 2), M_Int(vm, instr, 3),
            M_Int(vm, instr, 4));
        break;
    }
    case M_OP_EASE_ALPHA:
    case M_OP_EASE_ALPHA2: {
        const bool second = instr->opcode == M_OP_EASE_ALPHA2;
        M_StartInterp(vm, instr, second ? ANM_INTERP_ALPHA2 : ANM_INTERP_ALPHA);
        uint32_t *const start = second ? &vm->color2_start : &vm->color_start;
        uint32_t *const goal = second ? &vm->color2_goal : &vm->color_goal;
        const uint32_t color = second ? vm->color2 : vm->color;
        *start = M_WithAlpha(*start, M_Channel(color, 24));
        *goal = M_WithAlpha(*goal, M_Int(vm, instr, 2));
        break;
    }
    case M_OP_EASE_ROTATION:
        M_StartInterp(vm, instr, ANM_INTERP_ROTATION);
        vm->rotation_start = vm->rotation;
        vm->rotation_goal = M_FloatVec3(vm, instr, 2);
        vm->rotation_changed = true;
        break;
    default:
        M_StartInterp(vm, instr, ANM_INTERP_SCALE);
        vm->scale_start[0] = vm->scale_x;
        vm->scale_start[1] = vm->scale_y;
        vm->scale_goal[0] = M_Float(vm, instr, 2);
        vm->scale_goal[1] = M_Float(vm, instr, 3);
        vm->scale_changed = true;
        break;
    }
    return M_NEXT;
}

static M_FLOW M_RunLook(ANM_VM *const vm, ANM_INSTR *const instr)
{
    switch (instr->opcode) {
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
    case M_OP_COLOR:
        vm->color = M_WithRgb(
            vm->color, M_Int(vm, instr, 0), M_Int(vm, instr, 1),
            M_Int(vm, instr, 2));
        break;
    case M_OP_ALPHA2:
        vm->color2 = M_WithAlpha(vm->color2, M_Int(vm, instr, 0));
        break;
    case M_OP_COLOR2:
        vm->color2 = M_WithRgb(
            vm->color2, M_Int(vm, instr, 0), M_Int(vm, instr, 1),
            M_Int(vm, instr, 2));
        break;
    case M_OP_FLIP_X:
        vm->flip_x = !vm->flip_x;
        vm->scale_x = -vm->scale_x;
        vm->scale_changed = true;
        break;
    case M_OP_FLIP_Y:
        vm->flip_y = !vm->flip_y;
        vm->scale_y = -vm->scale_y;
        vm->scale_changed = true;
        break;
    case M_OP_ROTATION:
        vm->rotation = M_FloatVec3(vm, instr, 0);
        vm->rotation_changed = true;
        break;
    case M_OP_ROTATION_SPEED:
        vm->rotation_speed = M_FloatVec3(vm, instr, 0);
        vm->rotation_changed = true;
        break;
    case M_OP_SCALE_SPEED:
        vm->scale_speed_x = M_Float(vm, instr, 0);
        vm->scale_speed_y = M_Float(vm, instr, 1);
        break;
    case M_OP_BLEND:
        vm->blend_mode = (uint8_t)(instr->args[0].i & 3);
        break;
    case M_OP_POS: {
        const VEC3 pos = M_FloatVec3(vm, instr, 0);
        *(vm->move_origin ? &vm->origin : &vm->pos) = pos;
        break;
    }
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
    case M_OP_NO_DEPTH_WRITE:
        vm->no_depth_write = (instr->args[0].i & 1) != 0;
        break;
    case M_OP_FLAG_13:
        vm->flag_13 = (instr->args[0].i & 1) != 0;
        break;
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
            ? Mem_AllocArrZ((size_t)count * 2, sizeof(ANM_VERTEX))
            : nullptr;
        break;
    }
    case M_OP_IGNORE_PHOTO_HOLD:
        vm->ignore_photo_hold = (instr->args[0].i & 0xff) != 0;
        break;
    case M_OP_LAYER:
        vm->layer = instr->args[0].i & 0xff;
        break;
    case M_OP_USE_COLOR2:
        vm->use_color2 = (instr->args[0].i & 0xff) != 0;
        break;
    case M_OP_FOLLOW_HEADING:
        vm->follow_heading = (instr->args[0].i & 0xff) != 0;
        break;
    case M_OP_RANDOM_SOURCE:
        vm->effect_random = (instr->args[0].i & 0xff) != 0;
        break;
    default:
        break;
    }
    return M_NEXT;
}

static M_FLOW M_Run(ANM_VM *const vm, ANM_INSTR *const instr, const float speed)
{
    switch (instr->opcode) {
    case M_OP_END:
    case M_OP_DELETE:
        vm->visible = false;
        vm->pc = -1;
        return M_ENDED;
    case M_OP_STATIC:
        vm->pc = -1;
        return M_ENDED;
    case M_OP_FULL_SPEED:
        vm->full_speed = M_Int(vm, instr, 0) != 0;
        return M_NEXT;
    case M_OP_JUMP:
        M_Jump(vm, instr->args[0].i, instr->args[1].i);
        return M_GOTO;
    case M_OP_LOOP: {
        int32_t *const counter = M_IntDest(vm, instr, 0);
        *counter = M_Wrap((int64_t)*counter - 1);
        if (M_Int(vm, instr, 0) > 0) {
            M_Jump(vm, instr->args[1].i, instr->args[2].i);
            return M_GOTO;
        }
        return M_NEXT;
    }
    case M_OP_WAIT:
        if (vm->wait.current == 0) {
            FrameTimer_Set(&vm->wait, M_Int(vm, instr, 0));
        } else {
            FrameTimer_Advance(&vm->wait, -1.0f, speed);
        }
        if (vm->wait.current <= 0) {
            FrameTimer_Set(&vm->wait, 0);
            return M_NEXT;
        }
        FrameTimer_Advance(&vm->time, -1.0f, speed);
        return M_PAUSE;
    case M_OP_STOP_HIDDEN:
    case M_OP_STOP:
        if (instr->opcode == M_OP_STOP_HIDDEN) {
            vm->visible = false;
        }
        if (vm->pending_interrupt == 0) {
            vm->stopped = true;
            FrameTimer_Advance(&vm->time, -1.0f, speed);
            return M_PAUSE;
        }
        if (!M_TakeInterrupt(vm)) {
            FrameTimer_Advance(&vm->time, -1.0f, speed);
            return M_PAUSE;
        }
        return M_GOTO;
    case M_OP_RETURN:
        vm->time = vm->interrupt_return_time;
        vm->pc = vm->interrupt_return_pc;
        return M_GOTO;
    default:
        break;
    }
    const int16_t op = instr->opcode;
    if (op >= M_OP_SET_INT && op <= M_OP_MOD3_FLOAT) {
        return M_RunArith(vm, instr);
    }
    if (op >= M_OP_JUMP_EQ_INT && op <= M_OP_JUMP_GE_FLOAT) {
        if (M_Compare(vm, instr)) {
            M_Jump(vm, instr->args[2].i, instr->args[3].i);
            return M_GOTO;
        }
        return M_NEXT;
    }
    if (op >= M_OP_RAND_INT && op <= M_OP_NORMALIZE_ANGLE) {
        return M_RunMath(vm, instr);
    }
    if (op == M_OP_FADE || (op >= M_OP_EASE_POS && op <= M_OP_EASE_SCALE)
        || op == M_OP_EASE_COLOR2 || op == M_OP_EASE_ALPHA2) {
        return M_RunEase(vm, instr);
    }
    return M_RunLook(vm, instr);
}

void Anm_EffectRandomSeed(const uint16_t seed)
{
    RandomState_Seed(&m_EffectRandom, seed);
}

void Anm_InitVm(ANM_VM *const vm)
{
    M_Clear(vm);
    vm->scale_x = 1.0f;
    vm->scale_y = 1.0f;
    vm->color = COLOR_WHITE;
    vm->matrix = Mat4_Identity();
    vm->visible = true;
    vm->shown = true;
    vm->rotation_changed = true;
    FrameTimer_Reset(&vm->time);
}

void Anm_StartScript(ANM_VM *const vm, const int32_t slot, const int32_t script)
{
    const ANM_FILE *const file = Anm_GetFile(slot);
    if (file == nullptr || script < 0 || script >= file->script_count) {
        M_Clear(vm);
        return;
    }
    Anm_InitVm(vm);
    vm->script_index = (int16_t)script;
    vm->font_width = 15;
    vm->font_height = 15;
    vm->file = slot;
    vm->visible = false;
    vm->script = &file->scripts[script];
    vm->pc = 0;
    Anm_Step(vm);
}

void Anm_SetSprite(ANM_VM *const vm, const int32_t sprite)
{
    const ANM_FILE *const file = Anm_GetFile(vm->file);
    if (file == nullptr || sprite < 0 || sprite >= file->sprite_count) {
        return;
    }
    const ANM_SPRITE *const data = &file->sprites[sprite];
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

bool Anm_Step(ANM_VM *const vm)
{
    if (vm->pc < 0 || vm->script == nullptr) {
        return true;
    }
    if (vm->paused) {
        return false;
    }
    const float speed = vm->full_speed ? 1.0f : GameTime_GetSpeed();
    if (vm->pending_interrupt != 0 && !M_TakeInterrupt(vm)) {
        FrameTimer_Advance(&vm->time, -1.0f, speed);
        M_Animate(vm, speed);
        FrameTimer_Tick(&vm->time, speed);
        return false;
    }
    while (vm->pc < vm->script->count) {
        ANM_INSTR *const instr = &vm->script->instrs[vm->pc];
        if (instr->time > vm->time.current) {
            break;
        }
        const M_FLOW flow = M_Run(vm, instr, speed);
        if (flow == M_ENDED) {
            return true;
        }
        if (flow == M_PAUSE) {
            break;
        }
        if (flow == M_NEXT) {
            vm->pc++;
        }
    }
    M_Animate(vm, speed);
    FrameTimer_Tick(&vm->time, speed);
    return false;
}
