#include "th09/effect_pool.h"

#include "th09/anm.h"
#include "th09/enemy/pool.h"
#include "th09/game_time.h"
#include "th09/playfield.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_SHARED_DRAW_PRIORITY 0x1e
#define M_BASE_PRIORITY 0x13
#define M_PLAY_AREA_Z 0.08f
#define M_SIDE_SLOTS (EFFECT_SIDE_COUNT + EFFECT_SIDE_RESERVED_COUNT + 1)
#define M_SHARED_SLOTS (EFFECT_SHARED_COUNT + EFFECT_SHARED_RESERVED_COUNT + 1)

typedef struct {
    int32_t script; // in etama.anm; 0 for a type that does not run yet
    void (*init)(EFFECT *effect);
    // Returns false to end the effect.
    bool (*update)(EFFECT *effect);
    // Draws the effect in place of its sprite.
    void (*draw)(EFFECT *effect, const ANM_DRAW *draw);
} M_TYPE;

typedef struct {
    EFFECT *effects; // count, then reserved_count, then a spare
    int32_t count;
    int32_t reserved_count;
    int32_t next;
    // The active effects in slot order, as the last update found them.
    EFFECT *drawn[M_SHARED_SLOTS];
    int32_t drawn_count;
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
} M_POOL;

static EFFECT m_SideEffects[SIDE_SHARED][M_SIDE_SLOTS];
static EFFECT m_SharedEffects[M_SHARED_SLOTS];
static M_POOL m_Pools[SIDE_COUNT] = {
    [SIDE_P1] = {
        .effects = m_SideEffects[SIDE_P1],
        .count = EFFECT_SIDE_COUNT,
        .reserved_count = EFFECT_SIDE_RESERVED_COUNT,
    },
    [SIDE_P2] = {
        .effects = m_SideEffects[SIDE_P2],
        .count = EFFECT_SIDE_COUNT,
        .reserved_count = EFFECT_SIDE_RESERVED_COUNT,
    },
    [SIDE_SHARED] = {
        .effects = m_SharedEffects,
        .count = EFFECT_SHARED_COUNT,
        .reserved_count = EFFECT_SHARED_RESERVED_COUNT,
    },
};

static void M_InitRing(EFFECT *const effect)
{
    effect->origin = effect->pos;
    effect->angle = effect->velocity.x;
    effect->radius = effect->velocity.y;
    effect->ring.width = effect->velocity.z;
    effect->ring.radius_y = 0.0f;
    effect->ring.turn = 0.0f;
    effect->ring.waves = 0.0f;
    effect->ring.segments = 0x18;
}

static void M_InitMoveOut(EFFECT *const effect)
{
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(effect->velocity.x, 256.0f, &x, &y);
    effect->pos.x += x;
    effect->pos.y += y;
    effect->vm.rotation.z =
        Angle_AddNormalize(effect->velocity.x, MATH_HALF_PI);
}

// The side that sends an EFFECT_SEND_SPIRIT, and the side it lands on.
static SIDE_ID M_SpiritSender(const EFFECT *const effect)
{
    return (SIDE_ID)(effect->type - EFFECT_SEND_SPIRIT);
}

static SIDE_ID M_SpiritTarget(const EFFECT *const effect)
{
    return M_SpiritSender(effect) == SIDE_P1 ? SIDE_P2 : SIDE_P1;
}

// Draws a tangent of a spirit's flight: the radius, then the angle, as the
// original evaluates the arguments.
static VEC3 M_DrawTangent(void)
{
    const float radius = Random_F32InRange(256.0f) + 64.0f;
    const float angle = Random_F32SignedInRange(MATH_PI);
    VEC3 tangent = {};
    X87_SinCosScale(angle, radius, &tangent.x, &tangent.y);
    return tangent;
}

static void M_InitSpirit(EFFECT *const effect)
{
    effect->send.start = effect->pos;
    effect->send.end =
        Playfield_ToScreen(M_SpiritTarget(effect), effect->velocity);
    effect->send.end.z = effect->velocity.z;
    effect->send.start_tangent = M_DrawTangent();
    effect->send.end_tangent = M_DrawTangent();
    effect->send.frames = Random_F32InRange(100.0f) + 60.0f;
}

// Flies the spirit along its curve, then lands it on the other side.
static bool M_Spirit(EFFECT *const effect)
{
    const float frames = Timer_GetFloat(&effect->timer);
    if (frames < effect->send.frames) {
        const float t = frames / effect->send.frames;
        const float f00 = (2.0f * t + 1.0f) * (t - 1.0f) * (t - 1.0f);
        const float f01 = (3.0f - 2.0f * t) * t * t;
        const float f10 = (1.0f - t) * (1.0f - t) * t;
        const float f11 = (t - 1.0f) * t * t;
        const VEC3 *const start = &effect->send.start;
        const VEC3 *const end = &effect->send.end;
        const VEC3 *const from = &effect->send.start_tangent;
        const VEC3 *const to = &effect->send.end_tangent;
        effect->pos.x =
            f00 * start->x + f10 * from->x + f01 * end->x + f11 * to->x;
        effect->pos.y =
            f00 * start->y + f10 * from->y + f01 * end->y + f11 * to->y;
        return true;
    }
    EnemyPool_SpawnSpirit(
        M_SpiritTarget(effect), effect->send.load.sprite,
        effect->send.load.color, effect->velocity, effect->send.load.speed);
    return false;
}

static bool M_Ring(EFFECT *const effect)
{
    const ANM_VM *const vm = &effect->vm;
    effect->ring.segments = vm->int_vars[0];
    effect->ring.waves = (float)vm->int_vars[1];
    effect->ring.width = vm->scale_x;
    effect->radius = vm->pos_offset.x;
    effect->ring.radius_y = vm->pos_offset.y;
    effect->angle = vm->rotation.z;
    effect->ring.turn = vm->rotation.y;
    return true;
}

// Sets the positions of a ring's vertex pair: at angle, radius outer out
// and inner in, or with outer_y and inner_y the y radii of an ellipse
// turned by turn.
static void M_PlaceRingPair(
    const EFFECT *const effect, ANM_STRIP_VERTEX *const pair, const float angle,
    const float outer, const float inner, const float *const outer_y,
    const float *const inner_y)
{
    const float radii[2] = { outer, inner };
    for (int32_t i = 0; i < 2; i++) {
        VEC3 pos = {};
        X87_SinCosScale(angle, radii[i], &pos.x, &pos.y);
        if (outer_y != nullptr) {
            const float radius_y = i == 0 ? *outer_y : *inner_y;
            float unused = 0.0f;
            X87_SinCosScale(angle, radius_y, &unused, &pos.y);
            VEC3 turned = {};
            Angle_Rotate2D(&turned, &pos, -effect->ring.turn);
            pos.x = turned.x;
            pos.y = turned.y;
        }
        pos = Playfield_ToScreen(effect->side, Vec3_Add(pos, effect->origin));
        pos.z = 0.0f;
        pair[i].pos = pos;
    }
}

// Sets the colors and texture coordinates of count vertices: the sprite's
// v runs down the strip and its u across it.
static void M_FillRingStrip(
    const ANM_VM *const vm, ANM_STRIP_VERTEX *const vertices,
    const int32_t count)
{
    const ANM_SPRITE *const sprite = vm->sprite_data;
    const float top = sprite->v1 + vm->uv_scroll_y;
    const float height = sprite->v1 - sprite->v0;
    const float step = height / (float)((count + 1) / 2 - 1);
    const float sides[2] = {
        sprite->u0 + vm->uv_scroll_x,
        sprite->u1 + vm->uv_scroll_x,
    };
    for (int32_t side = 0; side < 2; side++) {
        float v = top;
        for (int32_t i = side; i < count; i += 2) {
            vertices[i].uv = (VEC2) { sides[side], v };
            vertices[i].color = vm->color;
            v -= step;
        }
    }
}

static void M_DrawRing(EFFECT *const effect, const ANM_DRAW *const draw)
{
    const int32_t segments = effect->ring.segments;
    if (segments < 1 || segments > EFFECT_RING_SEGMENT_COUNT
        || effect->vm.sprite_data == nullptr) {
        return;
    }
    ANM_STRIP_VERTEX vertices[EFFECT_RING_SEGMENT_COUNT * 2 + 2];
    const int32_t count = segments * 2 + 2;
    M_FillRingStrip(&effect->vm, vertices, count);
    const float delta = MATH_TWO_PI / (float)segments;
    const float half = effect->ring.width / X87_Sin((MATH_PI - delta) / 2.0f);
    const float inner = effect->radius - half;
    const float outer = effect->radius + half;
    const float radius_y = effect->ring.radius_y;
    float angle = effect->angle;
    float wave = effect->ring.turn;
    const float wave_step = MATH_TWO_PI * effect->ring.waves / (float)segments;
    if (radius_y != 0.0f && effect->ring.waves == 0.0f) {
        angle = 0.0f;
    }
    for (int32_t i = 0; i <= segments; i++) {
        ANM_STRIP_VERTEX *const pair = &vertices[i * 2];
        if (radius_y == 0.0f) {
            if (angle >= MATH_PI) {
                angle -= MATH_TWO_PI;
            }
            M_PlaceRingPair(
                effect, pair, angle, outer, inner, nullptr, nullptr);
        } else if (effect->ring.waves == 0.0f) {
            const float outer_y = half + radius_y;
            const float inner_y = radius_y - half;
            M_PlaceRingPair(
                effect, pair, angle, outer, inner, &outer_y, &inner_y);
        } else {
            if (angle >= MATH_PI) {
                angle -= MATH_TWO_PI;
            }
            if (wave >= MATH_PI) {
                wave -= MATH_TWO_PI;
            }
            const float wobble = X87_Cos(wave) * radius_y;
            M_PlaceRingPair(
                effect, pair, angle, outer + wobble, inner + wobble, nullptr,
                nullptr);
            wave += wave_step;
        }
        angle += delta;
    }
    Anm_DrawStrip(&effect->vm, vertices, count, draw);
}

// The types with a script 0 do not run yet; see EFFECT_TYPE.
static const M_TYPE m_Types[EFFECT_TYPE_COUNT] = {
    [0] = { 28, nullptr, nullptr, nullptr },
    [EFFECT_SEND_SPIRIT] = { 35, M_InitSpirit, M_Spirit, nullptr },
    [EFFECT_SEND_SPIRIT + 1] = { 36, M_InitSpirit, M_Spirit, nullptr },
    [5] = { 32, nullptr, nullptr, nullptr },
    [EFFECT_RING] = { 86, M_InitRing, M_Ring, M_DrawRing },
    [8] = { 87, M_InitRing, M_Ring, M_DrawRing },
    [9] = { 85, nullptr, nullptr, nullptr },
    [EFFECT_MOVE_OUT] = { 89, M_InitMoveOut, nullptr, nullptr },
    [12] = { 90, M_InitMoveOut, nullptr, nullptr },
    [13] = { 91, M_InitRing, M_Ring, M_DrawRing },
    [14] = { 92, M_InitRing, M_Ring, M_DrawRing },
    [15] = { 93, M_InitRing, M_Ring, M_DrawRing },
    [19] = { 53, nullptr, nullptr, nullptr },
    [20] = { 28, nullptr, nullptr, nullptr },
    [21] = { 29, nullptr, nullptr, nullptr },
    [22] = { 30, nullptr, nullptr, nullptr },
    [23] = { 31, nullptr, nullptr, nullptr },
};

static CHAIN_STATUS M_Update(void *const arg)
{
    M_POOL *const pool = arg;
    // session: holds every pool still in the two freeze states of
    // stateFlags & 0x1800 and while P1's flag 0 is set.
    pool->drawn_count = 0;
    for (int32_t i = 0; i < pool->count + pool->reserved_count; i++) {
        EFFECT *const effect = &pool->effects[i];
        if (!effect->active) {
            continue;
        }
        const M_TYPE *const type = &m_Types[effect->type];
        if (type->update != nullptr && !type->update(effect)) {
            effect->active = false;
            continue;
        }
        if (Anm_Step(&effect->vm)) {
            effect->active = false;
            continue;
        }
        Timer_TickAt(&effect->timer, GameTime_GetSpeed());
        pool->drawn[pool->drawn_count++] = effect;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    M_POOL *const pool = arg;
    const SIDE_ID side = (SIDE_ID)(pool - m_Pools);
    const ANM_DRAW draw = Playfield_GetDraw(side);
    for (int32_t i = 0; i < pool->drawn_count; i++) {
        EFFECT *const effect = pool->drawn[i];
        const M_TYPE *const type = &m_Types[effect->type];
        if (type->draw != nullptr) {
            type->draw(effect, &draw);
            continue;
        }
        ANM_VM *const vm = &effect->vm;
        if (side == SIDE_SHARED) {
            vm->pos = effect->pos;
            vm->pos.z = 0.0f;
        } else {
            vm->pos = Playfield_ToScreen(side, effect->pos);
            vm->pos.z = M_PLAY_AREA_Z;
        }
        vm->pos = Vec3_Add(vm->pos, vm->pos_offset);
        Anm_Draw(vm, &draw);
    }
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    if (Anm_GetSpriteEntry(EFFECT_FIRST_SCRIPT)->slot != ANM_SLOT_BULLET) {
        return Anm_Load(ANM_SLOT_BULLET, "etama.anm", EFFECT_FIRST_SCRIPT);
    }
    return OK;
}

static void M_Start(
    const SIDE_ID side, EFFECT *const effect, const EFFECT_TYPE type,
    const VEC3 pos, const VEC3 velocity, const uint32_t color)
{
    const M_TYPE *const info = &m_Types[type];
    ASSERT(info->script != 0);
    memset(effect, 0, sizeof(*effect));
    effect->type = (int8_t)type;
    effect->active = true;
    effect->side = side;
    effect->pos = pos;
    effect->velocity = velocity;
    Anm_StartScript(&effect->vm, info->script + EFFECT_FIRST_SCRIPT);
    effect->vm.z_write_off = true;
    effect->vm.color = color;
    effect->vm.pos_offset = (VEC3) {};
    if (info->init != nullptr) {
        info->init(effect);
    }
}

static EFFECT *M_Spawn(
    const SIDE_ID side, const EFFECT_TYPE type, const VEC3 pos,
    const VEC3 velocity, int32_t count, const uint32_t color)
{
    M_POOL *const pool = &m_Pools[side];
    EFFECT *effect = &pool->effects[pool->next];
    int32_t tries;
    for (tries = 0; tries < pool->count; tries++) {
        pool->next++;
        if (pool->next >= pool->count) {
            pool->next = 0;
        }
        if (!effect->active) {
            M_Start(side, effect, type, pos, velocity, color);
            count--;
            if (count == 0) {
                break;
            }
        }
        effect = pool->next == 0 ? pool->effects : effect + 1;
    }
    if (tries >= pool->count) {
        return &pool->effects[pool->count + pool->reserved_count];
    }
    return effect;
}

RESULT EffectPool_Register(const SIDE_ID side)
{
    M_POOL *const pool = &m_Pools[side];
    const int16_t priority = (int16_t)(M_BASE_PRIORITY + side);
    pool->next = 0;
    pool->drawn_count = 0;
    EffectPool_Reset(side);
    Chain_InitElem(&pool->calc, M_Update, pool);
    pool->calc.added = M_Added;
    MUST(Chain_AddCalc(&pool->calc, priority));
    Chain_InitElem(&pool->draw, M_Draw, pool);
    if (side == SIDE_SHARED) {
        return Chain_AddDraw(&pool->draw, M_SHARED_DRAW_PRIORITY);
    }
    return Chain_AddDraw(&pool->draw, priority);
}

void EffectPool_Remove(const SIDE_ID side)
{
    Chain_Remove(&m_Pools[side].calc);
    Chain_Remove(&m_Pools[side].draw);
}

void EffectPool_Reset(const SIDE_ID side)
{
    M_POOL *const pool = &m_Pools[side];
    const size_t slots = (size_t)(pool->count + pool->reserved_count + 1);
    memset(pool->effects, 0, slots * sizeof(EFFECT));
}

EFFECT *EffectPool_Spawn(
    const SIDE_ID side, const EFFECT_TYPE type, const VEC3 pos,
    const int32_t count, const uint32_t color)
{
    return M_Spawn(side, type, pos, (VEC3) {}, count, color);
}

EFFECT *EffectPool_SpawnMoving(
    const SIDE_ID side, const EFFECT_TYPE type, const VEC3 pos,
    const VEC3 velocity, const int32_t count, const uint32_t color)
{
    return M_Spawn(side, type, pos, velocity, count, color);
}

EFFECT *EffectPool_SpawnReserved(
    const SIDE_ID side, const EFFECT_TYPE type, const VEC3 pos,
    const int32_t slot, const uint32_t color)
{
    EFFECT *const effect = EffectPool_GetReserved(side, slot);
    M_Start(side, effect, type, pos, (VEC3) {}, color);
    effect->reserved_slot = slot;
    return effect;
}

EFFECT *EffectPool_GetReserved(const SIDE_ID side, const int32_t slot)
{
    M_POOL *const pool = &m_Pools[side];
    ASSERT(slot >= 0 && slot < pool->reserved_count);
    return &pool->effects[pool->count + slot];
}

EFFECT *EffectPool_SendSpirit(
    const SIDE_ID from, const VEC3 pos, const int16_t sub, const int16_t level)
{
    VEC3 velocity = {};
    velocity.x = Random_F32SignedInRange(g_Playfield->area.width * 0.5f - 8.0f);
    velocity.y = Random_F32InRange(128.0f);
    EFFECT *const effect = M_Spawn(
        SIDE_SHARED, (EFFECT_TYPE)(EFFECT_SEND_SPIRIT + from), pos, velocity, 1,
        COLOR_WHITE);
    effect->send.load.sprite = sub;
    effect->send.load.color = level;
    return effect;
}
