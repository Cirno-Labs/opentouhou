#include "th07/effect_pool.h"

#include "th07/anm.h"
#include "th07/game_time.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/session.h"
#include "th07/settings.h"
#include "th07/stage.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#define M_CALC_PRIORITY 11
#define M_DRAW_PRIORITY 9
#define M_FIRST_SLOT 0x11
#define M_SLOT_COUNT 4
#define M_PETAL_SPRITE 0x2d8
#define M_STAGE_SCRIPT 0x2dc
#define M_RUN_COUNT (EFFECT_COUNT + EFFECT_RESERVED_COUNT)

typedef enum {
    M_LIST_PLAY_AREA,
    M_LIST_PETALS,
    M_LIST_PROJECTED,
    M_LIST_PLAY_AREA_ADD, // draw list 0 with additive blending
    M_LIST_COUNT,
} M_LIST;

typedef struct {
    EFFECT *effects[M_RUN_COUNT];
    int32_t count;
} M_DRAW_LIST;

typedef struct {
    int32_t script;
    void (*init)(EFFECT *effect);
    bool (*update)(EFFECT *effect);
} M_TYPE;

// Lists the effect files of one stage: the first goes to M_FIRST_SLOT,
// the extra one, if any, to extra_slot with its own script.
typedef struct {
    int32_t spell_backgrounds;
    const char *path;
    const char *extra_path;
    int32_t extra_slot;
    int32_t extra_script;
} M_STAGE_EFFECTS;

static const M_STAGE_EFFECTS m_StageEffects[] = {
    [0] = { 1, "data/eff01.anm", nullptr, 0, 0 },
    [STAGE_1] = { 1, "data/eff01.anm", nullptr, 0, 0 },
    [STAGE_2] = { 1, "data/eff02.anm", nullptr, 0, 0 },
    [STAGE_3] = { 1, "data/eff03.anm", nullptr, 0, 0 },
    [STAGE_4] = { 2, "data/eff04.anm", "data/eff04b.anm", 0x12, 0x2dd },
    [STAGE_5] = { 2, "data/eff05.anm", nullptr, 0, 0 },
    [STAGE_6] = { 2, "data/eff05.anm", "data/eff06.anm", 0x13, 0x2de },
    [STAGE_EXTRA] = { 1, "data/eff02.anm", "data/eff07.anm", 0x12, 0x2dd },
    [STAGE_PHANTASM] = { 2, "data/eff07.anm", "data/eff08.anm", 0x13, 0x2de },
};

static EFFECT m_Effects[M_RUN_COUNT + 1];
static int32_t m_Next;
static M_DRAW_LIST m_Lists[M_LIST_COUNT];
// The original's constructor sets it to 1 and every reset zeroes it, so
// EFFECT_PETAL draws transparent.
static float m_ColorScale[4];
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

// Returns v / f as D3DX does: multiplied by the reciprocal of f.
static VEC3 M_Div(const VEC3 v, const float f)
{
    return Vec3_Scale(v, 1.0f / f);
}

static VEC3 M_Neg(const VEC3 v)
{
    return (VEC3) { -v.x, -v.y, -v.z };
}

static float M_RandomAngle(void)
{
    return Random_F32() * MATH_TWO_PI - MATH_PI;
}

static VEC3 M_CameraCenter(void)
{
    const STAGE_CAMERA *const camera = &g_Stage->camera.current;
    return Vec3_Add(M_Div(camera->at, 2.0f), camera->eye);
}

static void M_InitDrift(EFFECT *const effect)
{
    effect->step.x = (Random_F32() * 256.0f - 128.0f) / 12.0f;
    effect->step.y = (Random_F32() * 256.0f - 128.0f) / 12.0f;
    effect->step.z = 0.0f;
    effect->acceleration = M_Div(M_Neg(effect->step), 19.0f);
    effect->step = Vec3_Scale(effect->step, GameTime_GetSpeed());
    effect->acceleration =
        Vec3_Scale(effect->acceleration, GameTime_GetSpeed());
}

static void M_InitDriftFast(EFFECT *const effect)
{
    effect->step.x = (Random_F32() * 256.0f - 128.0f) * 4.0f / 33.0f;
    effect->step.y = (Random_F32() * 256.0f - 128.0f) * 4.0f / 33.0f;
    effect->step.z = 0.0f;
    effect->acceleration = M_Div(M_Neg(effect->step), 20.0f);
    effect->step = Vec3_Scale(effect->step, GameTime_GetSpeed());
    effect->acceleration =
        Vec3_Scale(effect->acceleration, GameTime_GetSpeed());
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
    effect->axis = Vec3_Scale(effect->axis, Random_F32() * 1.5f + 1.0f);
}

static void M_SetPetalSprite(EFFECT *const effect)
{
    Anm_SetSprite(&effect->vm, M_PETAL_SPRITE);
    effect->vm.color |= 0xffffffu;
}

// Shows the petal sprite as often as the cherry is full. The cherry counts
// from its offset, but the percentage divides by the whole maximum.
static void M_RollPetalSprite(EFFECT *const effect)
{
    int32_t percent = g_Session->cherry.value - g_Session->cherry.offset;
    percent = percent * 100 / g_Session->cherry.max;
    if ((uint32_t)percent >= Random_U32InRange(100)) {
        M_SetPetalSprite(effect);
    }
}

static void M_RollPetalSpin(EFFECT *const effect)
{
    effect->vm.rotation.z = M_RandomAngle();
    effect->vm.rotation.x = Random_F32() * 0.06283186f - 0.031415928f;
}

// Keeps acceleration.z of the effect the slot held before, as the original.
static void M_InitPetal(EFFECT *const effect)
{
    const STAGE_CAMERA *const camera = &g_Stage->camera.current;
    const VEC3 back = M_Neg(camera->at);
    effect->true_pos = Vec3_Add(camera->at, camera->eye);
    effect->true_pos.x += Random_F32() * 120.0f - 60.0f + back.x / 2.0f;
    effect->true_pos.y += Random_F32() * 200.0f - 100.0f + back.y / 2.0f;
    effect->true_pos.z += Random_F32() * 100.0f - 100.0f + back.z / 2.0f;
    effect->step.x = Random_F32() * 0.06f - 0.03f + effect->velocity.x;
    effect->step.y = Random_F32() * 0.06f - 0.03f + effect->velocity.y;
    effect->step.z = Random_F32() * 0.1f + 0.03f + effect->velocity.z;
    effect->acceleration.x = Random_F32() * 0.0002f - 0.0001f;
    effect->acceleration.y = Random_F32() * 0.0002f - 0.0001f;
    effect->step = Vec3_Scale(effect->step, GameTime_GetSpeed());
    effect->acceleration =
        Vec3_Scale(effect->acceleration, GameTime_GetSpeed());
    effect->draw_list = 1;
    effect->vm.rotation.z = M_RandomAngle();
    effect->vm.rotation.x = Random_F32() * 0.031415928f - 0.015707964f;
    M_RollPetalSprite(effect);
}

// Starts a petal that circles the camera's view at velocity.x frames a
// radian.
static void M_InitPetalCircling(EFFECT *const effect, const bool rising)
{
    effect->true_pos.x = Random_F32() * 160.0f - 80.0f;
    effect->true_pos.y = Random_F32() * 160.0f - 80.0f;
    effect->true_pos.z = Random_F32() * 100.0f - 50.0f;
    effect->step.x = -effect->true_pos.y / effect->velocity.x;
    effect->step.y = effect->true_pos.x / effect->velocity.x;
    effect->step.z =
        rising ? Random_F32() * 0.1f + 0.09f : -(Random_F32() * 0.2f) - 0.06f;
    effect->true_pos = Vec3_Add(effect->true_pos, M_CameraCenter());
    effect->step = Vec3_Scale(effect->step, GameTime_GetSpeed());
    effect->draw_list = 1;
    M_RollPetalSpin(effect);
    if (rising) {
        M_RollPetalSprite(effect);
    } else {
        M_SetPetalSprite(effect);
    }
    effect->acceleration = (VEC3) {};
}

// The drift's step is not scaled by the game speed, as the original.
static void M_InitPetalDrift(EFFECT *const effect)
{
    effect->true_pos.x = Random_F32() * 160.0f - 80.0f;
    effect->true_pos.y = Random_F32() * 160.0f - 80.0f;
    effect->true_pos.z = Random_F32() * 100.0f - 100.0f;
    effect->step.x = Random_F32() * 0.06f - 0.03f + effect->velocity.x;
    effect->step.y = Random_F32() * 0.06f - 0.03f + effect->velocity.y;
    effect->step.z = Random_F32() * 0.02f + 0.01f + effect->velocity.z;
    effect->true_pos = Vec3_Add(effect->true_pos, M_CameraCenter());
    effect->draw_list = 1;
    M_RollPetalSpin(effect);
    M_SetPetalSprite(effect);
    effect->acceleration = (VEC3) {};
}

static void M_InitPetalFalling(EFFECT *const effect)
{
    effect->true_pos.x = Random_F32() * 160.0f - 80.0f;
    effect->true_pos.y = Random_F32() * 160.0f - 80.0f;
    effect->true_pos.z = Random_F32() * 200.0f - 0.0f;
    effect->step.x = Random_F32() * 0.06f - 0.03f + effect->velocity.x;
    effect->step.y = Random_F32() * 0.06f - 0.03f + effect->velocity.y;
    effect->step.z = -(Random_F32() * 0.1f) + effect->velocity.z;
    effect->true_pos = Vec3_Add(effect->true_pos, M_CameraCenter());
    effect->step = Vec3_Scale(effect->step, GameTime_GetSpeed());
    effect->draw_list = 1;
    M_RollPetalSpin(effect);
    M_SetPetalSprite(effect);
    effect->vm.rotation_speed.z *= 2.0f;
    effect->acceleration = (VEC3) { 0.0f, 0.0f, -0.015f };
}

static void M_InitOrbit(EFFECT *const effect)
{
    effect->draw_list = 2;
}

static void M_InitPetalRising(EFFECT *const effect)
{
    M_InitPetalCircling(effect, true);
}

static void M_InitPetalSinking(EFFECT *const effect)
{
    M_InitPetalCircling(effect, false);
}

static bool M_Move(EFFECT *const effect)
{
    effect->pos = Vec3_Add(effect->pos, effect->step);
    effect->step = Vec3_Add(effect->step, effect->acceleration);
    return true;
}

// Circles origin at radius about axis, at angle, flattened in z. Once
// fade_out is set, fades out and grows over 16 frames, then ends.
static bool M_Orbit(EFFECT *const effect)
{
    const VEC3 n = Vec3_Normalize(effect->axis);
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
        v = Vec3_Normalize(v);
    }
    v = Vec3_Scale(v, effect->radius);
    v = Mat4_TransformCoord(v, &m);
    v.z *= 6.0f;
    effect->pos = Vec3_Add(effect->origin, v);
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

// Ends a petal that leaves the stage camera's view or reaches z 0.
static bool M_Petal(EFFECT *const effect)
{
    const STAGE_CAMERA *const camera = &g_Stage->camera.current;
    effect->step = Vec3_Add(effect->step, effect->acceleration);
    effect->true_pos = Vec3_Add(effect->true_pos, effect->step);
    effect->pos = effect->true_pos;
    const VEC3 v = Vec3_Normalize(Vec3_Sub(effect->pos, camera->eye));
    if (Vec3_Dot(camera->dir, v) < 0.94f) {
        return false;
    }
    effect->vm.rotation.z =
        Angle_AddNormalize(effect->vm.rotation.z, effect->vm.rotation.x);
    effect->vm.rotation_changed = true;
    return effect->pos.z < 0.0f;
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

static bool M_Diverge(EFFECT *const effect)
{
    M_Along(effect, Timer_GetFloat(&effect->timer) * 256.0f / 30.0f);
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

static bool M_AtCamera(EFFECT *const effect)
{
    effect->true_pos =
        Vec3_Add(g_Stage->camera.current.at, g_Stage->camera.current.eye);
    effect->pos = effect->true_pos;
    effect->pos.z = 0.0f;
    effect->draw_list = 3;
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

static const M_TYPE m_Types[] = {
    [EFFECT_EXPLOSION] = { 0x2ab, nullptr, nullptr },
    [EFFECT_EXPLOSION_SPIN] = { 0x2ac, nullptr, nullptr },
    [EFFECT_EXPLOSION_LARGE] = { 0x2ad, nullptr, nullptr },
    [EFFECT_BOMB_SPARK] = { 0x2ae, M_InitDriftFast, M_Move },
    [EFFECT_PARTICLE + 0] = { 0x2b3, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 1] = { 0x2b4, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 2] = { 0x2b5, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 3] = { 0x2b6, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 4] = { 0x2b7, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 5] = { 0x2b8, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 6] = { 0x2b9, M_InitDrift, M_Move },
    [EFFECT_PARTICLE + 7] = { 0x2ba, M_InitDrift, M_Move },
    [EFFECT_SHOCKWAVE] = { 0x2bb, nullptr, nullptr },
    [EFFECT_ORBIT + 0] = { 0x2bc, M_InitOrbit, M_Orbit },
    [EFFECT_ORBIT + 1] = { 0x2bc, M_InitOrbit, M_Orbit },
    [EFFECT_ORBIT + 2] = { 0x2bc, M_InitOrbit, M_Orbit },
    [EFFECT_SPELL_BACKGROUND] = { 0x2dc, nullptr, nullptr },
    [EFFECT_CHARGE] = { 0x2af, M_InitConverge, M_ConvergeFast },
    [EFFECT_CHARGE_LONG] = { 0x2b0, M_InitConverge, M_ConvergeSlow },
    [EFFECT_SPARK] = { 0x2bd, nullptr, nullptr },
    [EFFECT_PETAL] = { 0x2bf, M_InitPetal, M_Petal },
    [EFFECT_KNIFE_BOMB] = { 0x2c3, nullptr, nullptr },
    [EFFECT_BURST] = { 0x2c0, M_InitDiverge, M_Burst },
    [EFFECT_AT_CAMERA] = { 0x304, nullptr, M_AtCamera },
    [EFFECT_PLAYER_AURA] = { 0x2c2, nullptr, M_FollowPlayer },
    [EFFECT_SPELL_CIRCLE] = { 0x2da, nullptr, nullptr },
    [EFFECT_PETAL_RISING] = { 0x2bf, M_InitPetalRising, M_Petal },
    [EFFECT_PETAL_SINKING] = { 0x2bf, M_InitPetalSinking, M_Petal },
    [EFFECT_BORDER] = { 0x2db, nullptr, nullptr },
    [EFFECT_DIVERGE] = { 0x2b2, M_InitConverge, M_Diverge },
    [EFFECT_PETAL_DRIFT] = { 0x2bf, M_InitPetalDrift, M_Petal },
    [EFFECT_PETAL_FALLING] = { 0x2bf, M_InitPetalFalling, M_Petal },
    [EFFECT_BURST + 10] = { 0x2c1, M_InitDiverge, M_Burst },
    [EFFECT_CHARGE_ALT] = { 0x2b1, M_InitConverge, M_ConvergeFast },
};

static M_LIST M_ListOf(const EFFECT *const effect)
{
    switch (effect->draw_list) {
    case 0:
        return effect->vm.blend_add ? M_LIST_PLAY_AREA_ADD : M_LIST_PLAY_AREA;
    case 1:
    case 3:
        return M_LIST_PETALS;
    default:
        return M_LIST_PROJECTED;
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
        const M_TYPE *const type = &m_Types[effect->type];
        if ((type->update != nullptr && !type->update(effect))
            || Anm_Step(&effect->vm)) {
            effect->active = false;
            continue;
        }
        Timer_TickAt(&effect->timer, GameTime_GetSpeed());
        M_DRAW_LIST *const list = &m_Lists[M_ListOf(effect)];
        list->effects[list->count++] = effect;
    }
    return CHAIN_CONTINUE;
}

static void M_DrawInPlayArea(
    const M_DRAW_LIST *const list, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < list->count; i++) {
        EFFECT *const effect = list->effects[i];
        effect->vm.pos = effect->pos;
        effect->vm.pos.x = g_Playfield->area.x + effect->vm.pos.x;
        effect->vm.pos.y = g_Playfield->area.y + effect->vm.pos.y;
        Anm_Draw(&effect->vm, draw);
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const ANM_DRAW draw = Playfield_GetDraw();
    M_DrawInPlayArea(&m_Lists[M_LIST_PLAY_AREA], &draw);
    const M_DRAW_LIST *const projected = &m_Lists[M_LIST_PROJECTED];
    for (int32_t i = 0; i < projected->count; i++) {
        EFFECT *const effect = projected->effects[i];
        effect->vm.pos = effect->pos;
        Anm_DrawProjected(&effect->vm, &draw);
    }
    M_DrawInPlayArea(&m_Lists[M_LIST_PLAY_AREA_ADD], &draw);
    return CHAIN_CONTINUE;
}

static uint8_t M_ScaleChannel(
    const uint32_t color, const int32_t shift, const float scale)
{
    const int32_t t = X87_Ftol((float)(uint8_t)(color >> shift) * scale);
    return (uint8_t)(t > 0xff ? 0xff : t);
}

static uint32_t M_ScaleColor(const uint32_t color)
{
    return (uint32_t)M_ScaleChannel(color, 16, m_ColorScale[0]) << 16
        | (uint32_t)M_ScaleChannel(color, 8, m_ColorScale[1]) << 8
        | (uint32_t)M_ScaleChannel(color, 0, m_ColorScale[2])
        | (uint32_t)M_ScaleChannel(color, 24, m_ColorScale[3]) << 24;
}

static void M_Reset(void)
{
    for (int32_t i = 0; i <= M_RUN_COUNT; i++) {
        m_Effects[i] = (EFFECT) {};
    }
    m_Next = 0;
    for (int32_t i = 0; i < M_LIST_COUNT; i++) {
        m_Lists[i].count = 0;
    }
    for (int32_t i = 0; i < 4; i++) {
        m_ColorScale[i] = 0.0f;
    }
}

static RESULT M_Added(void *const arg)
{
    M_Reset();
    const int32_t stage = g_Session->run.stage;
    if (stage < 0 || stage >= (int32_t)ARRAY_SIZE(m_StageEffects)) {
        Stage_UseSpellBackgrounds(0, g_Stage->spell_background.count);
        return OK;
    }
    const M_STAGE_EFFECTS *const effects = &m_StageEffects[stage];
    Stage_UseSpellBackgrounds(0, effects->spell_backgrounds);
    MUST(Anm_Load(M_FIRST_SLOT, effects->path, M_STAGE_SCRIPT));
    if (effects->extra_path == nullptr) {
        return OK;
    }
    return Anm_Load(
        effects->extra_slot, effects->extra_path, effects->extra_script);
}

static void M_Deleted(void *const arg)
{
    for (int32_t i = 0; i < M_SLOT_COUNT; i++) {
        Anm_Free(M_FIRST_SLOT + i);
    }
}

// Starts effect as type, with the order of the original's spawn functions.
static void M_Start(
    EFFECT *const effect, const EFFECT_TYPE type, const VEC3 pos,
    const VEC3 velocity, const bool z_write_off, const uint32_t color)
{
    effect->draw_list = 0;
    effect->active = true;
    effect->type = (int8_t)type;
    effect->pos = pos;
    Anm_StartScript(&effect->vm, m_Types[type].script);
    if (z_write_off) {
        effect->vm.z_write_off = true;
    }
    effect->vm.color = color;
    Timer_Set(&effect->timer, 0);
    effect->fade_out = false;
    effect->fade_frames = 0;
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
            M_Start(effect, type, pos, velocity, z_write_off, color);
            count--;
            if (count == 0) {
                break;
            }
        }
        effect = m_Next == 0 ? m_Effects : effect + 1;
    }
    return tries >= EFFECT_COUNT ? &m_Effects[M_RUN_COUNT] : effect;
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

EFFECT *EffectPool_SpawnReserved(
    const EFFECT_TYPE type, const VEC3 pos, const int32_t slot,
    const uint32_t color)
{
    EFFECT *const effect = &m_Effects[EFFECT_COUNT + slot];
    M_Start(effect, type, pos, (VEC3) {}, true, color);
    return effect;
}

// Moves inactive effects of those types too, as the original.
void EffectPool_OffsetPetals(const VEC3 offset)
{
    for (int32_t i = 0; i < EFFECT_COUNT; i++) {
        EFFECT *const effect = &m_Effects[i];
        if (effect->type == EFFECT_PETAL
            || effect->type == EFFECT_PETAL_FALLING) {
            effect->true_pos = Vec3_Add(effect->true_pos, offset);
        }
    }
}

void EffectPool_StartPetalsFalling(void)
{
    for (int32_t i = 0; i < EFFECT_COUNT; i++) {
        if (m_Effects[i].type == EFFECT_PETAL_DRIFT) {
            m_Effects[i].acceleration.z = -0.01f;
        }
    }
}

void EffectPool_SetColorScale(
    const float red, const float green, const float blue, const float alpha)
{
    m_ColorScale[0] = red;
    m_ColorScale[1] = green;
    m_ColorScale[2] = blue;
    m_ColorScale[3] = alpha;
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
        const uint32_t color = effect->vm.color;
        if (effect->type == EFFECT_PETAL) {
            effect->vm.color = M_ScaleColor(color);
        }
        effect->vm.pos = effect->pos;
        if (effect->draw_list == 1) {
            Anm_DrawProjected(&effect->vm, &draw);
        } else {
            Anm_DrawProjected3D(&effect->vm, &draw);
        }
        effect->vm.color = color;
    }
}
