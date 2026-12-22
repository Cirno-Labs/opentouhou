#include "th08/effect_pool.h"

#include "th08/anm.h"
#include "th08/enemy.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/scene.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/stage.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/sse.h"

#include <string.h>

#define M_CALC_PRIORITY 13
#define M_DRAW_PRIORITY 12
#define M_STAGE_SLOT 9
#define M_LAST_SPELL_CARD 0xd8
#define M_RUN_COUNT                                                            \
    (EFFECT_COUNT + EFFECT_IN_ORDER_COUNT + EFFECT_RESERVED_COUNT)
#define M_SPARE M_RUN_COUNT
#define M_PLAY_AREA_Z 0.07f
#define M_NEAR_Z 0.04f
#define M_BOSS_PETAL_NONE -9999.0f

typedef enum {
    M_LIST_PLAY_AREA,
    M_LIST_PETALS,
    M_LIST_PROJECTED,
    M_LIST_NEAR,
    M_LIST_PLAY_AREA_ADD, // draw list 0 with additive blending
    M_LIST_COUNT,
} M_LIST;

typedef struct {
    EFFECT *effects[M_RUN_COUNT];
    int32_t count;
} M_DRAW_LIST;

typedef struct {
    int32_t script; // in etama.anm
    void (*init)(EFFECT *effect);
    bool (*update)(EFFECT *effect);
} M_TYPE;

static const char *const m_StagePaths[] = {
    [STAGE_1] = "eff01.anm",     [STAGE_2] = "eff02.anm",
    [STAGE_3] = "eff03.anm",     [STAGE_4A] = "eff04a.anm",
    [STAGE_4B] = "eff04b.anm",   [STAGE_5] = "eff05.anm",
    [STAGE_6A] = "eff06.anm",    [STAGE_6B] = "eff07.anm",
    [STAGE_EXTRA] = "eff08.anm",
};

// The Last Spells' effects, from card M_LAST_SPELL_CARD on.
static const char *const m_LastSpellPaths[] = {
    "eff09sk.anm", "eff09ym.anm", "eff09al.anm",
    "eff09rm.anm", "eff09yy.anm", "eff09yk.anm",
};

static EFFECT m_Effects[M_RUN_COUNT + 1];
static int32_t m_Next;
static M_DRAW_LIST m_Lists[M_LIST_COUNT];
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static VEC3 M_Neg(const VEC3 v)
{
    return (VEC3) { -v.x, -v.y, -v.z };
}

// Returns v / f as D3DX does: multiplied by the reciprocal of f.
static VEC3 M_Div(const VEC3 v, const float f)
{
    return Vec3_Scale(v, 1.0f / f);
}

static float M_RandomAngle(void)
{
    return Random_F32InRange(MATH_TWO_PI) - MATH_PI;
}

// Scales each channel of color by that of scale, 0x100 for 1.
static uint32_t M_ScaleColor(const uint32_t color, const uint32_t scale)
{
    uint32_t scaled = 0;
    for (int32_t shift = 0; shift < 32; shift += 8) {
        const uint32_t c = (color >> shift) & 0xffu;
        const uint32_t s = (scale >> shift) & 0xffu;
        scaled |= ((c * s) >> 8) << shift;
    }
    return scaled;
}

static void M_InitDrift(EFFECT *const effect)
{
    effect->step.x = (Random_F32InRange(256.0f) - 128.0f) / 12.0f;
    effect->step.y = (Random_F32InRange(256.0f) - 128.0f) / 12.0f;
    effect->step.z = 0.0f;
    effect->acceleration = M_Div(M_Neg(effect->step), 19.0f);
    effect->step = Vec3_Scale(effect->step, GameTime_GetSpeed());
    effect->acceleration =
        Vec3_Scale(effect->acceleration, GameTime_GetSpeed());
}

static void M_InitDriftFast(EFFECT *const effect)
{
    effect->step.x = (Random_F32InRange(256.0f) - 128.0f) * 4.0f / 33.0f;
    effect->step.y = (Random_F32InRange(256.0f) - 128.0f) * 4.0f / 33.0f;
    effect->step.z = 0.0f;
    effect->acceleration = M_Div(M_Neg(effect->step), 20.0f);
    effect->step = Vec3_Scale(effect->step, GameTime_GetSpeed());
    effect->acceleration =
        Vec3_Scale(effect->acceleration, GameTime_GetSpeed());
}

static void M_InitOrbit(EFFECT *const effect)
{
    effect->draw_list = 2;
    effect->axis = (VEC3) {};
    effect->radius = 0.0f;
}

static void M_InitConverge(EFFECT *const effect)
{
    effect->origin = effect->pos;
    effect->origin.z = 0.0f;
    const float angle = M_RandomAngle();
    effect->axis = (VEC3) { X87_Cos(angle), X87_Sin(angle), 0.0f };
}

static void M_InitDiverge(EFFECT *const effect)
{
    const float angle = effect->velocity.x > -990.0f
        ? Angle_AddNormalize(effect->velocity.x, 0.0f)
        : M_RandomAngle();
    effect->origin = effect->pos;
    effect->origin.z = 0.0f;
    effect->axis = (VEC3) { X87_Cos(angle), X87_Sin(angle), 0.0f };
    effect->axis = Vec3_Scale(effect->axis, Random_F32InRange(1.5f) + 1.0f);
}

static void M_InitPetal(EFFECT *const effect)
{
    const STAGE_CAMERA *const camera = &g_Stage->camera.current;
    const VEC3 back = M_Neg(camera->at);
    effect->true_pos = Vec3_Add(camera->at, camera->eye);
    effect->true_pos.x += Random_F32InRange(120.0f) - 60.0f + back.x / 2.0f;
    effect->true_pos.y += Random_F32InRange(200.0f) - 100.0f + back.y / 2.0f;
    effect->true_pos.z += Random_F32InRange(100.0f) - 100.0f + back.z / 2.0f;
    effect->step.x = Random_F32InRange(0.06f) - 0.03f + effect->velocity.x;
    effect->step.y = Random_F32InRange(0.06f) - 0.03f + effect->velocity.y;
    effect->step.z = Random_F32InRange(0.1f) + 0.03f + effect->velocity.z;
    effect->acceleration.x = Random_F32InRange(0.0002f) - 0.0001f;
    effect->acceleration.y = Random_F32InRange(0.0002f) - 0.0001f;
    effect->step = Vec3_Scale(effect->step, GameTime_GetSpeed());
    effect->acceleration =
        Vec3_Scale(effect->acceleration, GameTime_GetSpeed());
    effect->draw_list = 1;
    effect->vm.rotation.z = M_RandomAngle();
    effect->vm.rotation.x = Random_F32InRange(0.031415928f) - 0.015707964f;
}

// Starts a boss petal scattered spread_y up and down from drop_y, falling
// at step_y, or at velocity.y when step_y is not given.
static void M_InitBossPetalAt(
    EFFECT *const effect, const float spread_y, const float drop_y,
    const float *const step_y)
{
    const STAGE_CAMERA *const camera = &g_Stage->camera.current;
    const VEC3 back = M_Neg(camera->at);
    effect->true_pos = Vec3_Add(camera->at, camera->eye);
    effect->true_pos.x += Random_F32SignedInRange(60.0f) + back.x / 2.0f;
    effect->true_pos.y +=
        Random_F32SignedInRange(spread_y) - drop_y + back.y / 2.0f;
    effect->true_pos.z += Random_F32InRange(100.0f) - 100.0f + back.z / 2.0f;
    effect->step.x = Random_F32SignedInRange(0.001f) + effect->velocity.x;
    const float y = step_y != nullptr ? *step_y : effect->velocity.y;
    effect->step.y = Random_F32SignedInRange(0.03f) + y;
    effect->step.z = -Random_F32InRange(0.1f) - 0.3f + effect->velocity.z;
    effect->acceleration.x = Random_F32SignedInRange(0.0001f);
    effect->acceleration.y = Random_F32SignedInRange(0.0001f);
    effect->acceleration.z = -0.0003f;
    effect->step = Vec3_Scale(effect->step, GameTime_GetSpeed());
    effect->acceleration =
        Vec3_Scale(effect->acceleration, GameTime_GetSpeed());
    effect->draw_list = 1;
    // The boss's position, and the drift that the draw adds.
    effect->vm.pos_offset.x = M_BOSS_PETAL_NONE;
    effect->vm.move_from.x = 0.0f;
    effect->vm.move_to = (VEC3) {};
    effect->vm.rotate_from = (VEC3) {};
}

static void M_InitBossPetal(EFFECT *const effect)
{
    M_InitBossPetalAt(effect, 100.0f, 50.0f, nullptr);
}

static void M_InitBossPetalHigh(EFFECT *const effect)
{
    const float step_y = 0.4f;
    M_InitBossPetalAt(effect, 200.0f, 200.0f, &step_y);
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

static void M_InitRingNear(EFFECT *const effect)
{
    M_InitRing(effect);
    effect->near = true;
}

static bool M_Move(EFFECT *const effect)
{
    effect->pos = Vec3_Add(effect->pos, effect->step);
    effect->step = Vec3_Add(effect->step, effect->acceleration);
    return true;
}

// Circles origin at radius about axis, at angle, at z 0. Once fade_out is
// set, fades out and grows over 16 frames, then ends.
static bool M_Orbit(EFFECT *const effect)
{
    const VEC3 n = Sse_Vec3Normalize(effect->axis);
    const float s = X87_Sin(effect->angle);
    const float c = X87_Cos(effect->angle);
    effect->rotation = (VEC4) { n.x * s, n.y * s, n.z * s, c };
    const MAT4 m = Mat4_RotationQuaternion(effect->rotation);
    // The cross product of n and (0, 0, 1), written out as the original
    // does.
    VEC3 v = {
        n.y * 1.0f - n.z * 0.0f,
        n.z * 0.0f - n.x * 1.0f,
        n.x * 0.0f - n.y * 0.0f,
    };
    if (!(Vec3_Dot(v, v) < 0.00001f)) {
        v = Sse_Vec3Normalize(v);
    }
    v = Vec3_Scale(v, effect->radius);
    v = Sse_Vec3TransformCoord(v, &m);
    v.z *= 6.0f;
    effect->pos = Vec3_Add(v, effect->origin);
    effect->pos.z = 0.0f;
    if (effect->fade_out) {
        effect->fade_frames++;
        if (effect->fade_frames >= 16) {
            return false;
        }
        const float alpha = 1.0f - (float)effect->fade_frames / 16.0f;
        effect->vm.color = (effect->vm.color & 0xffffffu)
            | ((uint32_t)X87_Ftol(alpha * 255.0f) << 24);
        effect->vm.scale_y = 2.0f - alpha;
        effect->vm.scale_x = effect->vm.scale_y;
    }
    return true;
}

// Places the effect distance along axis from origin.
static void M_Along(EFFECT *const effect, const float distance)
{
    effect->pos = Vec3_Add(Vec3_Scale(effect->axis, distance), effect->origin);
}

static bool M_ConvergeFast(EFFECT *const effect)
{
    M_Along(effect, 256.0f - Timer_GetFloat(&effect->timer) * 256.0f / 60.0f);
    effect->pos.z = 0.0f;
    return true;
}

static bool M_ConvergeSlow(EFFECT *const effect)
{
    M_Along(effect, 256.0f - Timer_GetFloat(&effect->timer) * 256.0f / 240.0f);
    return true;
}

// Bursts out 128 along axis from origin over 90 frames, slowing down.
static bool M_Burst(EFFECT *const effect)
{
    float f = Timer_GetFloat(&effect->timer) / 90.0f;
    f = 1.0f - (1.0f - f) * (1.0f - f);
    effect->pos = Vec3_Add(
        Vec3_Scale(Vec3_Scale(effect->axis, f), 128.0f), effect->origin);
    effect->pos.z = 0.0f;
    return true;
}

static bool M_FollowPlayer(EFFECT *const effect)
{
    if (effect->vm.script == nullptr || effect->vm.pc < 0) {
        return false;
    }
    effect->pos = g_Player->pos;
    return true;
}

// Moves a petal along its step. Returns false once it leaves the stage
// camera's view.
static bool M_Fall(EFFECT *const effect)
{
    const STAGE_CAMERA *const camera = &g_Stage->camera.current;
    effect->step = Vec3_Add(effect->step, effect->acceleration);
    effect->true_pos = Vec3_Add(effect->true_pos, effect->step);
    effect->pos = effect->true_pos;
    const VEC3 v = Sse_Vec3Normalize(Vec3_Sub(effect->pos, camera->eye));
    return !(Vec3_Dot(camera->dir, v) < 0.94f);
}

// Ends a petal that leaves the stage camera's view or reaches z 0.
static bool M_Petal(EFFECT *const effect)
{
    if (!M_Fall(effect)) {
        return false;
    }
    effect->vm.rotation.z =
        Angle_AddNormalize(effect->vm.rotation.z, effect->vm.rotation.x);
    effect->vm.rotation_changed = true;
    return effect->pos.z < 0.0f;
}

// Eases a boss petal's drift center a tenth of the way to boss 0, from
// the boss itself the first time, while the boss takes damage.
static void M_FollowBoss(EFFECT *const effect)
{
    const ENEMY *const boss = g_EnemyPool->bosses[0];
    if (boss == nullptr || !boss->flags.takes_damage) {
        return;
    }
    VEC3 *const center = &effect->vm.pos_offset;
    if (center->x <= M_BOSS_PETAL_NONE) {
        *center = boss->move.pos;
    } else {
        *center = Vec3_Add(
            Vec3_Scale(Vec3_Sub(boss->move.pos, *center), 0.1f), *center);
    }
}

static bool M_BossPetalHigh(EFFECT *const effect)
{
    if (!M_Fall(effect)) {
        return false;
    }
    M_FollowBoss(effect);
    return true;
}

static bool M_BossPetal(EFFECT *const effect)
{
    if (!M_Fall(effect)) {
        return false;
    }
    M_FollowBoss(effect);
    ANM_VM *const vm = &effect->vm;
    vm->use_color2 = true;
    vm->color2 = M_ScaleColor(vm->color, g_Stage->color_scale.vm.color);
    return true;
}

static bool M_Ring(EFFECT *const effect)
{
    effect->ring.width = effect->vm.scale_x;
    effect->radius = effect->vm.pos.x;
    return true;
}

static bool M_RingFull(EFFECT *const effect)
{
    const ANM_VM *const vm = &effect->vm;
    effect->ring.segments = vm->int_vars[0];
    effect->ring.waves = (float)vm->int_vars[1];
    effect->ring.width = vm->scale_x;
    effect->radius = vm->pos.x;
    effect->ring.radius_y = vm->pos.y;
    effect->angle = vm->rotation.z;
    effect->ring.turn = vm->rotation.y;
    return true;
}

static bool M_RingTimed(EFFECT *const effect)
{
    effect->ring.segments = 0x20;
    effect->ring.width = effect->vm.scale_x;
    effect->radius = effect->vm.pos.x;
    effect->ring.radius_y = effect->vm.pos.y;
    return effect->timer.current < 120;
}

static bool M_RingFade(EFFECT *const effect)
{
    effect->ring.width = effect->vm.scale_x;
    effect->radius = effect->vm.pos.x;
    effect->ring.radius_y = effect->vm.pos.y;
    effect->angle = effect->vm.rotation.z;
    return (effect->vm.color >> 24) != 0;
}

static bool M_RingAtSprite(EFFECT *const effect)
{
    const ANM_VM *const vm = &effect->vm;
    effect->ring.segments = vm->int_vars[0];
    effect->ring.waves = (float)vm->int_vars[1];
    effect->ring.width = vm->scale_x;
    effect->radius = vm->float_vars[1];
    effect->angle = vm->rotation.z;
    effect->ring.turn = vm->rotation.y;
    effect->origin = vm->pos;
    return true;
}

// The types missing here, 36, 37, 41 to 46 and 48, are the bombs' rings.
static const M_TYPE m_Types[] = {
    [EFFECT_EXPLOSION] = { 28, nullptr, nullptr },
    [EFFECT_EXPLOSION_SPIN] = { 29, nullptr, nullptr },
    [EFFECT_EXPLOSION_LARGE] = { 30, nullptr, nullptr },
    [EFFECT_BOMB_SPARK] = { 31, M_InitDriftFast, M_Move },
    [EFFECT_PARTICLE + 0] = { 36, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 1] = { 37, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 2] = { 38, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 3] = { 39, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 4] = { 40, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 5] = { 41, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 6] = { 42, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 7] = { 43, M_InitDrift, M_Move },
    [EFFECT_SHOCKWAVE] = { 44, nullptr, nullptr },
    [EFFECT_ORBIT + 0] = { 45, M_InitOrbit, M_Orbit },
    [EFFECT_ORBIT + 1] = { 45, M_InitOrbit, M_Orbit },
    [EFFECT_ORBIT + 2] = { 45, M_InitOrbit, M_Orbit },
    [16] = { 0, nullptr, nullptr },
    [EFFECT_CHARGE] = { 32, M_InitConverge, M_ConvergeFast },
    [EFFECT_CHARGE_LONG] = { 33, M_InitConverge, M_ConvergeSlow },
    [EFFECT_PETAL] = { 51, M_InitPetal, M_Petal },
    [EFFECT_SPARK] = { 56, nullptr, nullptr },
    [EFFECT_BURST] = { 52, M_InitDiverge, M_Burst },
    [EFFECT_PLAYER_AURA] = { 54, nullptr, M_FollowPlayer },
    [23] = { 104, nullptr, nullptr },
    [24] = { 104, nullptr, nullptr },
    [EFFECT_SPELL_CIRCLE] = { 35, nullptr, nullptr },
    [EFFECT_BURST + 5] = { 53, M_InitDiverge, M_Burst },
    [EFFECT_CHARGE_ALT] = { 34, M_InitConverge, M_ConvergeFast },
    [28] = { 57, nullptr, nullptr },
    [29] = { 58, nullptr, nullptr },
    [30] = { 59, nullptr, nullptr },
    [31] = { 60, nullptr, nullptr },
    [32] = { 48, nullptr, nullptr },
    [33] = { 49, nullptr, nullptr },
    [34] = { 50, nullptr, nullptr },
    [EFFECT_RING] = { 88, M_InitRing, M_Ring },
    [38] = { 71, nullptr, nullptr },
    [EFFECT_RING + 4] = { 76, M_InitRing, M_Ring },
    [EFFECT_RING_FULL] = { 81, M_InitRing, M_RingFull },
    [EFFECT_BOMB_RING] = { 82, M_InitRing, nullptr },
    [EFFECT_BOMB_RING + 1] = { 83, M_InitRing, nullptr },
    [EFFECT_BOMB_RING + 2] = { 83, M_InitRing, nullptr },
    [EFFECT_BOMB_RING + 3] = { 83, M_InitRing, nullptr },
    [EFFECT_BOMB_RING + 4] = { 83, M_InitRing, nullptr },
    [EFFECT_BOMB_RING + 5] = { 84, M_InitRing, nullptr },
    [47] = { 72, nullptr, nullptr },
    [EFFECT_BOMB_RING + 7] = { 85, M_InitRing, nullptr },
    [EFFECT_RING + 14] = { 86, M_InitRing, M_Ring },
    [EFFECT_RING_TIMED] = { 80, M_InitRing, M_RingTimed },
    [EFFECT_BOSS_PETAL] = { 73, M_InitBossPetal, M_BossPetal },
    [EFFECT_RING + 17] = { 77, M_InitRing, M_Ring },
    [EFFECT_RING_FADE] = { 88, M_InitRing, M_RingFade },
    [EFFECT_RING_FADE + 1] = { 88, M_InitRing, M_RingFade },
    [EFFECT_RING_FULL + 15] = { 87, M_InitRing, M_RingFull },
    [EFFECT_RING_FULL_NEAR] = { 96, M_InitRingNear, M_RingFull },
    [57] = { 55, nullptr, nullptr },
    [EFFECT_RING_FULL_NEAR + 2] = { 100, M_InitRingNear, M_RingFull },
    [EFFECT_RING + 24] = { 78, M_InitRing, M_Ring },
    [EFFECT_MOVE_OUT] = { 102, M_InitMoveOut, nullptr },
    [EFFECT_MOVE_OUT + 1] = { 103, M_InitMoveOut, nullptr },
    [EFFECT_STAGE_SPARKLE] = { 75, nullptr, nullptr },
    [EFFECT_BOSS_PETAL_HIGH] = { 74, M_InitBossPetalHigh, M_BossPetalHigh },
    [EFFECT_RING_AT_SPRITE] = { 77, M_InitRing, M_RingAtSprite },
    [EFFECT_RING_FULL_NEAR + 9] = { 98, M_InitRingNear, M_RingFull },
};

static bool M_IsRing(const EFFECT *const effect)
{
    const M_TYPE *const type = &m_Types[effect->type];
    return type->init == M_InitRing || type->init == M_InitRingNear;
}

static M_LIST M_ListOf(const EFFECT *const effect)
{
    switch (effect->draw_list) {
    case 0:
        if (effect->near) {
            return M_LIST_NEAR;
        }
        if (effect->vm.blend_mode == ANM_BLEND_ADD) {
            return M_LIST_PLAY_AREA_ADD;
        }
        return M_LIST_PLAY_AREA;
    case 2:
        return M_LIST_PROJECTED;
    default:
        return M_LIST_PETALS;
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    for (int32_t i = 0; i < M_LIST_COUNT; i++) {
        m_Lists[i].count = 0;
    }
    for (int32_t i = 0; i < M_RUN_COUNT; i++) {
        EFFECT *const effect = &m_Effects[i];
        if (!effect->active) {
            continue;
        }
        if (!g_Session->fight.deathbomb_freeze || effect->always_updates) {
            bool (*update)(EFFECT *effect) = effect->update;
            if (update == nullptr) {
                update = m_Types[effect->type].update;
            }
            if ((update != nullptr && !update(effect))
                || Anm_Step(&effect->vm)) {
                effect->active = false;
                continue;
            }
            Timer_TickAt(&effect->timer, GameTime_GetSpeed());
        }
        if (effect->type == EFFECT_RING_AT_SPRITE) {
            continue;
        }
        M_DRAW_LIST *const list = &m_Lists[M_ListOf(effect)];
        list->effects[list->count++] = effect;
    }
    return CHAIN_CONTINUE;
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
        pos = Vec3_Add(pos, effect->origin);
        pos.x = g_Playfield->area.x + pos.x;
        pos.y = g_Playfield->area.y + pos.y;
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

static void M_DrawInPlayArea(EFFECT *const effect, const float z)
{
    if (M_IsRing(effect)) {
        EffectPool_DrawRing(effect);
        return;
    }
    const ANM_DRAW draw = Playfield_GetDraw();
    ANM_VM *const vm = &effect->vm;
    vm->pos = effect->pos;
    vm->pos.x = g_Playfield->area.x + vm->pos.x;
    vm->pos.y = g_Playfield->area.y + vm->pos.y;
    vm->pos.z = z;
    vm->pos = Vec3_Add(vm->pos, vm->pos_offset);
    Anm_Draw(vm, &draw);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const ANM_DRAW draw = Playfield_GetDraw();
    const M_DRAW_LIST *const play_area = &m_Lists[M_LIST_PLAY_AREA];
    for (int32_t i = 0; i < play_area->count; i++) {
        M_DrawInPlayArea(play_area->effects[i], M_PLAY_AREA_Z);
    }
    const M_DRAW_LIST *const projected = &m_Lists[M_LIST_PROJECTED];
    for (int32_t i = 0; i < projected->count; i++) {
        EFFECT *const effect = projected->effects[i];
        effect->vm.pos = effect->pos;
        Anm_DrawProjected(&effect->vm, &draw);
    }
    const M_DRAW_LIST *const add = &m_Lists[M_LIST_PLAY_AREA_ADD];
    for (int32_t i = 0; i < add->count; i++) {
        M_DrawInPlayArea(add->effects[i], M_PLAY_AREA_Z);
    }
    return CHAIN_CONTINUE;
}

// Drifts a boss petal's drawn position towards the boss, faster and faster,
// and away from the player, while play runs.
static void M_DriftBossPetal(ANM_VM *const vm, VEC3 *const center)
{
    if (!Scene_IsOpen(SCENE_PAUSE) && !g_Session->run.out_of_lives) {
        const VEC3 target = Vec3_Add(*center, vm->move_to);
        VEC3 offset = Vec3_Sub(vm->pos_offset, target);
        if (vm->pos_offset.x > M_BOSS_PETAL_NONE) {
            offset.x += 32.0f;
            offset.y += 16.0f;
            offset.z = 0.0f;
            if (Vec3_Dot(offset, offset) < 25600.0f) {
                vm->move_from.x += 0.0005f;
                vm->move_to =
                    Vec3_Add(vm->move_to, Vec3_Scale(offset, vm->move_from.x));
            }
        }
        offset = Vec3_Sub(target, g_Player->pos);
        offset.x -= 32.0f;
        offset.y -= 16.0f;
        offset.z = 0.0f;
        if (Vec3_Dot(offset, offset) < 7744.0f) {
            vm->move_to = Vec3_Add(vm->move_to, Vec3_Scale(offset, 0.02f));
        }
    }
    *center = Vec3_Add(*center, vm->move_to);
}

static void M_Reset(void)
{
    memset(m_Effects, 0, sizeof(m_Effects));
    m_Next = 0;
    for (int32_t i = 0; i < M_LIST_COUNT; i++) {
        m_Lists[i].count = 0;
    }
}

static RESULT M_Added(void *const arg)
{
    M_Reset();
    Stage_UseSpellBackgrounds(0, 2);
    const int32_t stage = g_Session->run.stage;
    const int32_t card = g_Session->run.practice_spell_card;
    const char *path = nullptr;
    if (g_Session->run.in_spell_card_practice && card >= M_LAST_SPELL_CARD) {
        const int32_t last = card - M_LAST_SPELL_CARD;
        FAIL_IF(
            last >= (int32_t)ARRAY_SIZE(m_LastSpellPaths), "no spell card %d",
            card);
        path = m_LastSpellPaths[last];
    } else {
        FAIL_IF(stage < 0 || stage >= STAGE_COUNT, "no stage %d", stage);
        path = m_StagePaths[stage];
    }
    return Anm_Load(M_STAGE_SLOT, path, EFFECT_STAGE_FIRST_SCRIPT);
}

static void M_Deleted(void *const arg)
{
    Anm_Free(M_STAGE_SLOT);
}

// Starts a cleared effect as type, with the order of the original's spawn
// functions.
static void M_Start(
    EFFECT *const effect, const EFFECT_TYPE type, const VEC3 pos,
    const VEC3 velocity, const bool z_write_off, const uint32_t color)
{
    effect->active = true;
    effect->type = (int8_t)type;
    effect->pos = pos;
    Anm_StartScript(&effect->vm, m_Types[type].script + EFFECT_FIRST_SCRIPT);
    if (z_write_off) {
        effect->vm.z_write_off = true;
    }
    effect->vm.color = color;
    effect->vm.pos_offset = (VEC3) {};
    effect->velocity = velocity;
    if (m_Types[type].init != nullptr) {
        m_Types[type].init(effect);
    }
}

static EFFECT *M_Spawn(
    const EFFECT_TYPE type, const VEC3 pos, const VEC3 velocity,
    const bool z_write_off, int32_t count, const uint32_t color)
{
    EFFECT *effect = &m_Effects[m_Next];
    int32_t tries;
    for (tries = 0; tries < EFFECT_COUNT; tries++) {
        m_Next++;
        if (m_Next >= EFFECT_COUNT) {
            m_Next = 0;
        }
        if (!effect->active) {
            memset(effect, 0, sizeof(*effect));
            M_Start(effect, type, pos, velocity, z_write_off, color);
            count--;
            if (count == 0) {
                break;
            }
        }
        effect = m_Next == 0 ? m_Effects : effect + 1;
    }
    return tries >= EFFECT_COUNT ? &m_Effects[M_SPARE] : effect;
}

static EFFECT *M_SpawnReserved(
    const EFFECT_TYPE type, const VEC3 pos, const VEC3 velocity,
    const int32_t slot, const uint32_t color)
{
    EFFECT *const effect =
        &m_Effects[EFFECT_COUNT + EFFECT_IN_ORDER_COUNT + slot];
    memset(effect, 0, sizeof(*effect));
    M_Start(effect, type, pos, velocity, true, color);
    return effect;
}

RESULT EffectPool_Register(void)
{
    M_Reset();
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void EffectPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}

EFFECT *EffectPool_Spawn(
    const EFFECT_TYPE type, const VEC3 pos, const int32_t count,
    const uint32_t color)
{
    return M_Spawn(type, pos, (VEC3) {}, true, count, color);
}

EFFECT *EffectPool_SpawnMoving(
    const EFFECT_TYPE type, const VEC3 pos, const VEC3 velocity,
    const int32_t count, const uint32_t color)
{
    return M_Spawn(type, pos, velocity, false, count, color);
}

EFFECT *EffectPool_SpawnInOrder(
    const EFFECT_TYPE type, const VEC3 pos, int32_t count, const uint32_t color)
{
    EFFECT *effect = &m_Effects[EFFECT_COUNT];
    int32_t i;
    for (i = 0; i < EFFECT_IN_ORDER_COUNT; i++, effect++) {
        if (effect->active) {
            continue;
        }
        effect->draw_list = 0;
        Timer_Set(&effect->timer, 0);
        effect->fade_out = false;
        effect->fade_frames = 0;
        M_Start(effect, type, pos, (VEC3) {}, false, color);
        count--;
        if (count == 0) {
            break;
        }
    }
    return i >= EFFECT_IN_ORDER_COUNT ? &m_Effects[M_SPARE] : effect;
}

EFFECT *EffectPool_SpawnReserved(
    const EFFECT_TYPE type, const VEC3 pos, const int32_t slot,
    const uint32_t color)
{
    return M_SpawnReserved(type, pos, (VEC3) {}, slot, color);
}

EFFECT *EffectPool_SpawnReservedMoving(
    const EFFECT_TYPE type, const VEC3 pos, const VEC3 velocity,
    const int32_t slot, const uint32_t color)
{
    return M_SpawnReserved(type, pos, velocity, slot, color);
}

void EffectPool_EndReserved(const int32_t slot)
{
    ASSERT(slot >= 0 && slot < EFFECT_RESERVED_COUNT);
    m_Effects[EFFECT_COUNT + EFFECT_IN_ORDER_COUNT + slot].active = false;
}

const EFFECT *EffectPool_GetReserved(const int32_t slot)
{
    ASSERT(slot >= 0 && slot < EFFECT_RESERVED_COUNT);
    return &m_Effects[EFFECT_COUNT + EFFECT_IN_ORDER_COUNT + slot];
}

// Moves inactive boss petals too, as the original.
void EffectPool_OffsetPetals(const VEC3 offset)
{
    for (int32_t i = 0; i < EFFECT_COUNT; i++) {
        EFFECT *const effect = &m_Effects[i];
        if (effect->type == EFFECT_BOSS_PETAL) {
            effect->true_pos = Vec3_Add(effect->true_pos, offset);
        }
    }
}

void EffectPool_DrawRing(const EFFECT *const effect)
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
    const float half = X87_DivSin(effect->ring.width, (MATH_PI - delta) / 2.0f);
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
            float wobble = 0.0f;
            float unused = 0.0f;
            X87_SinCosScale(wave, radius_y, &wobble, &unused);
            M_PlaceRingPair(
                effect, pair, angle, outer + wobble, inner + wobble, nullptr,
                nullptr);
            wave += wave_step;
        }
        angle += delta;
    }
    const ANM_DRAW draw = Playfield_GetDraw();
    Anm_DrawStrip(&effect->vm, vertices, count, &draw);
}

void EffectPool_DrawPetals(void)
{
    // Quality 1 draws none either: the original stops at the first odd
    // petal count, which is that of the first petal.
    if (g_Settings->effects_quality <= 1) {
        return;
    }
    ANM_DRAW draw = Playfield_GetDraw();
    draw.depth_test = GFX_DEPTH_LESS_EQUAL;
    const M_DRAW_LIST *const list = &m_Lists[M_LIST_PETALS];
    for (int32_t i = 0; i < list->count; i++) {
        EFFECT *const effect = list->effects[i];
        ANM_VM *const vm = &effect->vm;
        vm->pos = effect->pos;
        if (effect->draw_list == 4) {
            Anm_Draw(vm, &draw);
        } else if (effect->draw_list != 1) {
            Anm_DrawProjected3D(vm, &draw);
        } else if (
            effect->type == EFFECT_BOSS_PETAL
            || effect->type == EFFECT_BOSS_PETAL_HIGH) {
            Anm_DrawProjectedWithCallback(vm, &draw, M_DriftBossPetal);
        } else {
            Anm_DrawProjected(vm, &draw);
        }
    }
}

void EffectPool_DrawNear(void)
{
    const M_DRAW_LIST *const list = &m_Lists[M_LIST_NEAR];
    for (int32_t i = 0; i < list->count; i++) {
        EFFECT *const effect = list->effects[i];
        if (M_IsRing(effect)) {
            EffectPool_DrawRing(effect);
            continue;
        }
        const ANM_DRAW draw = Playfield_GetDraw();
        ANM_VM *const vm = &effect->vm;
        vm->pos = effect->pos;
        vm->pos.x = g_Playfield->area.x + vm->pos.x;
        vm->pos.y = g_Playfield->area.y + vm->pos.y;
        vm->pos = Vec3_Add(vm->pos, vm->pos_offset);
        vm->pos.z = M_NEAR_Z;
        Anm_Draw(vm, &draw);
    }
}
