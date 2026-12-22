#include "th09/ex_attack.h"

#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_UPDATE_PRIORITY 0xe
#define M_DRAW_PRIORITY 0x10
#define M_SCREEN_DRAW_PRIORITY 0x1d
#define M_Z 0.06f
#define M_DISC_STEP 0.2026834f

// Where each type lives: the character, and its index in the character's
// ex_attacks.
typedef struct {
    int8_t character;
    int8_t index;
} M_OWNER;

static const M_OWNER m_Owners[EX_ATTACK_TYPE_COUNT] = {
    { CHARACTER_REIMU, 0 },   { CHARACTER_REIMU, 1 },
    { CHARACTER_MARISA, 0 },  { CHARACTER_SAKUYA, 0 },
    { CHARACTER_SAKUYA, 1 },  { CHARACTER_CIRNO, 0 },
    { CHARACTER_MYSTIA, 0 },  { CHARACTER_MYSTIA, 1 },
    { CHARACTER_MYSTIA, 2 },  { CHARACTER_MYSTIA, 3 },
    { CHARACTER_CIRNO, 1 },   { CHARACTER_MYSTIA, 4 },
    { CHARACTER_MYSTIA, 5 },  { CHARACTER_YOUMU, 0 },
    { CHARACTER_REISEN, 0 },  { CHARACTER_LYRICA, 0 },
    { CHARACTER_TEWI, 0 },    { CHARACTER_YUUKA, 0 },
    { CHARACTER_AYA, 0 },     { CHARACTER_MEDICINE, 0 },
    { CHARACTER_KOMACHI, 0 }, { CHARACTER_EIKI, 0 },
    { CHARACTER_REISEN, 1 },  { CHARACTER_TEWI, 1 },
    { CHARACTER_AYA, 1 },     { CHARACTER_MERLIN, 0 },
    { CHARACTER_LUNASA, 0 },
};

// A side's limit is base + per_difficulty * difficulty, by its character.
// Lunasa's per_difficulty is the word after the original's table.
static const int32_t m_LimitBases[CHARACTER_COUNT] = {
    9, 8, 11, 20, 15, 25, 9, 9, 10, 10, 20, 10, 9, 10, 10, 10,
};

static const int32_t m_LimitSteps[CHARACTER_COUNT] = {
    1, 1, 1, 2, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 4779612,
};

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    CHAIN_ELEM screen_draw;
} M_ELEMS;

static EX_ATTACK_STATE m_State;
static M_ELEMS m_Elems;

const EX_ATTACK_STATE *const g_ExAttacks = &m_State;

static const EX_ATTACK_TYPE *M_GetType(const int32_t type)
{
    ASSERT(type >= 0 && type < EX_ATTACK_TYPE_COUNT);
    const M_OWNER *const owner = &m_Owners[type];
    return g_PlayerCharacters[owner->character]->ex_attacks[owner->index];
}

static void M_Free(EX_ATTACK *const attack)
{
    Mem_Free(attack->vms);
    Mem_Free(attack->data);
    attack->vms = nullptr;
    attack->data = nullptr;
    attack->vm_count = 0;
}

static void M_Start(
    const int32_t type, const SIDE_ID side, const VEC3 pos,
    const EX_ATTACK_AIM aim, EX_ATTACK *const parent)
{
    int32_t count = 0;
    for (int32_t i = 0; i < EX_ATTACK_COUNT; i++) {
        const EX_ATTACK *const attack = &m_State.attacks[i];
        count += attack->active && attack->side == side;
    }
    if (count >= m_State.limits[side]) {
        return;
    }
    const int32_t pan = side != SIDE_P1 ? SOUND_SIDE_PAN : -SOUND_SIDE_PAN;
    Sound_PlayEffectPanned(SOUND_EFFECT_EX_ATTACK, pan);
    EX_ATTACK *attack = nullptr;
    for (int32_t i = 0; i < EX_ATTACK_COUNT; i++) {
        if (!m_State.attacks[i].active) {
            attack = &m_State.attacks[i];
            break;
        }
    }
    if (attack == nullptr) {
        return;
    }
    memset(attack, 0, sizeof(*attack));
    attack->type = M_GetType(type);
    attack->active = true;
    attack->side = side;
    attack->target_side = side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
    attack->pos = pos;
    attack->aim = aim;
    attack->parent = parent;
    if (!attack->type->init(attack)) {
        M_Free(attack);
        attack->active = false;
    }
}

void ExAttack_Send(const int32_t type, const SIDE_ID side, const VEC3 pos)
{
    M_Start(type, side, pos, (EX_ATTACK_AIM) {}, nullptr);
}

void ExAttack_SendFromEnemy(
    const int32_t type, const SIDE_ID side, const VEC3 pos,
    const EX_ATTACK_AIM aim)
{
    const SIDE_ID from = side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
    M_Start(type, from, pos, aim, nullptr);
}

void ExAttack_SendFollower(
    const int32_t type, EX_ATTACK *const parent, const VEC3 pos)
{
    M_Start(type, parent->side, pos, (EX_ATTACK_AIM) {}, parent);
}

void *ExAttack_Alloc(
    EX_ATTACK *const attack, const int32_t vm_count, const size_t data_size)
{
    attack->vm_count = vm_count;
    attack->vms = Mem_AllocArrZ((size_t)vm_count, sizeof(ANM_VM));
    attack->data = Mem_AllocZ(data_size);
    return attack->data;
}

float ExAttack_DrawVelocity(VEC3 *const velocity, const float speed)
{
    const float angle = Random_F32InRange(-MATH_PI);
    velocity->z = 0.0f;
    X87_SinCosScale(angle, speed, &velocity->x, &velocity->y);
    return angle;
}

// Sets v to a random length up to 192 at a random angle. The original
// draws the length first, as it evaluates arguments from the right.
static void M_DrawTangent(VEC3 *const v)
{
    const float length = Random_F32InRange(192.0f);
    const float angle = Random_F32SignedInRange(MATH_PI);
    X87_SinCosScale(angle, length, &v->x, &v->y);
}

void ExAttack_DrawTangents(EX_ATTACK_FLIGHT *const flight)
{
    M_DrawTangent(&flight->start_tangent);
    M_DrawTangent(&flight->end_tangent);
}

static VEC3 M_ToScreen(const SIDE_ID side, const VEC3 pos)
{
    if (side == SIDE_SHARED) {
        return (VEC3) { pos.x, pos.y, 0.0f };
    }
    VEC3 screen = Playfield_ToScreen(side, pos);
    screen.z = 0.0f;
    return screen;
}

void ExAttack_AimFlight(
    const EX_ATTACK *const attack, EX_ATTACK_FLIGHT *const flight)
{
    flight->start = Playfield_ToScreen(g_Playfield->camera, attack->pos);
    flight->start.z = 0.0f;
    flight->end = M_ToScreen(attack->target_side, flight->landing);
    Playfield_SetCamera(attack->side);
}

bool ExAttack_Fly(
    EX_ATTACK *const attack, const EX_ATTACK_FLIGHT *const flight,
    const float frames)
{
    const float t = Timer_GetFloat(&attack->timer) / frames;
    const float f00 = (2.0f * t + 1.0f) * (t - 1.0f) * (t - 1.0f);
    const float f01 = (3.0f - 2.0f * t) * t * t;
    const float f10 = (1.0f - t) * (1.0f - t) * t;
    const float f11 = (t - 1.0f) * t * t;
    const VEC3 p0 = flight->start;
    const VEC3 p1 = flight->end;
    const VEC3 m0 = flight->start_tangent;
    const VEC3 m1 = flight->end_tangent;
    // The original adds the terms in a different order for each axis.
    attack->pos.x = f00 * p0.x + f01 * p1.x + f11 * m1.x + f10 * m0.x;
    attack->pos.y = f11 * m1.y + f01 * p1.y + f10 * m0.y + f00 * p0.y;
    if ((float)attack->timer.current <= frames) {
        return false;
    }
    attack->pos = flight->landing;
    attack->layer = attack->target_side;
    Timer_Set(&attack->timer, 0);
    return true;
}

void ExAttack_Break(EX_ATTACK *const attack)
{
    Timer_Set(&attack->timer, 0);
    for (int32_t i = 0; i < attack->vm_count; i++) {
        attack->vms[i].pending_interrupt = 1;
    }
}

void ExAttack_InitDisc(EX_ATTACK_DISC *const disc, const VEC3 center)
{
    disc->center = center;
    disc->uvs[0] = (VEC2) { 0.5f, 0.5f };
    float angle = -MATH_PI;
    float speed = Random_F32SignedInRange(0.06666667f);
    for (int32_t i = 0; i < EX_ATTACK_DISC_POINTS; i++) {
        if (angle >= MATH_PI) {
            angle -= MATH_TWO_PI;
        }
        float u = 0.0f;
        float v = 0.0f;
        X87_SinCosScale(angle, 0.5f, &u, &v);
        disc->uvs[i + 1] = (VEC2) { u + 0.5f, v + 0.5f };
        disc->radii[i] = Random_F32SignedInRange(8.0f) + 80.0f;
        disc->radius_speeds[i] = speed;
        speed += Random_F32SignedInRange(0.033333335f);
        if (speed < -0.06666667f) {
            speed = -0.06666667f;
        } else if (speed > 0.06666667f) {
            speed = 0.06666667f;
        }
        VEC3 *const point = &disc->points[i];
        point->z = 0.0f;
        X87_SinCosScale(angle, disc->radii[i], &point->x, &point->y);
        point->x += center.x;
        point->y += center.y;
        angle += M_DISC_STEP;
    }
}

void ExAttack_GrowDisc(EX_ATTACK_DISC *const disc)
{
    float angle = -MATH_PI;
    for (int32_t i = 0; i < EX_ATTACK_DISC_POINTS; i++) {
        disc->radii[i] += disc->radius_speeds[i];
        VEC3 *const point = &disc->points[i];
        X87_SinCosScale(angle, disc->radii[i], &point->x, &point->y);
        point->x += disc->center.x;
        point->y += disc->center.y;
        angle += M_DISC_STEP;
    }
}

void ExAttack_DrawDisc(
    const EX_ATTACK *const attack, const EX_ATTACK_DISC *const disc,
    const ANM_DRAW *const draw)
{
    const ANM_VM *const vm = &attack->vms[0];
    ANM_STRIP_VERTEX vertices[EX_ATTACK_DISC_POINTS + 1];
    vertices[0] = (ANM_STRIP_VERTEX) {
        .pos = Playfield_ToScreen(attack->layer, disc->center),
        .color = (vm->color & 0xff000000u) | 0xffffffu,
        .uv = disc->uvs[0],
    };
    // The original draws the first 31 rim points, then the first again.
    for (int32_t i = 1; i < EX_ATTACK_DISC_POINTS; i++) {
        vertices[i] = (ANM_STRIP_VERTEX) {
            .pos = Playfield_ToScreen(attack->layer, disc->points[i - 1]),
            .color = 0x8080ffu,
            .uv = disc->uvs[i],
        };
    }
    vertices[EX_ATTACK_DISC_POINTS] = vertices[1];
    // Blends as parts of vm after its own sprite.
    ANM_DRAW fan_draw = *draw;
    fan_draw.part = draw->part + 1;
    Anm_DrawFan(vm, vertices, EX_ATTACK_DISC_POINTS + 1, &fan_draw);
}

static CHAIN_STATUS M_Update([[maybe_unused]] void *const arg)
{
    if (Session_IsHeld() || g_Session->match.frozen[SIDE_P1]) {
        return CHAIN_CONTINUE;
    }
    memset(m_State.drawn_counts, 0, sizeof(m_State.drawn_counts));
    m_State.counts[SIDE_P1] = 0;
    m_State.counts[SIDE_P2] = 0;
    for (int32_t i = 0; i < EX_ATTACK_COUNT; i++) {
        EX_ATTACK *const attack = &m_State.attacks[i];
        if (!attack->active) {
            continue;
        }
        if (!attack->type->update(attack)) {
            M_Free(attack);
            attack->active = false;
            continue;
        }
        for (int32_t j = 0; j < attack->vm_count; j++) {
            Anm_Step(&attack->vms[j]);
        }
        const SIDE_ID layer = attack->layer;
        m_State.drawn[layer][m_State.drawn_counts[layer]++] = attack;
        m_State.counts[attack->side]++;
        Timer_TickAt(&attack->timer, GameTime_GetSpeed());
    }
    return CHAIN_CONTINUE;
}

static void M_DrawLayer(const SIDE_ID layer, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < m_State.drawn_counts[layer]; i++) {
        EX_ATTACK *const attack = m_State.drawn[layer][i];
        for (int32_t j = 0; j < attack->vm_count; j++) {
            ANM_VM *const vm = &attack->vms[j];
            if (vm->auto_rotate != 0) {
                vm->rotation.z = attack->angle;
                vm->rotation_changed = true;
            }
            const VEC3 pos = Vec3_Add(vm->pos_offset, attack->pos);
            vm->pos = M_ToScreen(layer, pos);
            vm->pos.z = M_Z;
            Anm_Draw(vm, draw);
        }
        if (attack->type->draw != nullptr) {
            attack->type->draw(attack, draw);
        }
    }
}

static CHAIN_STATUS M_Draw([[maybe_unused]] void *const arg)
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const ANM_DRAW draw = Playfield_GetDraw(side);
        M_DrawLayer(side, &draw);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawScreen([[maybe_unused]] void *const arg)
{
    // The attacks fly across the screen: they blend, as on the sides.
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.interpolate = true;
    M_DrawLayer(SIDE_SHARED, &draw);
    return CHAIN_CONTINUE;
}

static RESULT M_Added([[maybe_unused]] void *const arg)
{
    const int32_t difficulty = g_Session->run.difficulty;
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const int32_t character = g_Session->run.characters[side];
        m_State.limits[side] =
            m_LimitSteps[character] * difficulty + m_LimitBases[character];
    }
    ExAttack_Reset();
    return OK;
}

RESULT ExAttack_Register(void)
{
    memset(m_State.counts, 0, sizeof(m_State.counts));
    memset(m_State.drawn_counts, 0, sizeof(m_State.drawn_counts));
    Chain_InitElem(&m_Elems.calc, M_Update, nullptr);
    m_Elems.calc.added = M_Added;
    MUST(Chain_AddCalc(&m_Elems.calc, M_UPDATE_PRIORITY));
    Chain_InitElem(&m_Elems.draw, M_Draw, nullptr);
    MUST(Chain_AddDraw(&m_Elems.draw, M_DRAW_PRIORITY));
    Chain_InitElem(&m_Elems.screen_draw, M_DrawScreen, nullptr);
    return Chain_AddDraw(&m_Elems.screen_draw, M_SCREEN_DRAW_PRIORITY);
}

void ExAttack_Remove(void)
{
    ExAttack_Reset();
    Chain_Remove(&m_Elems.screen_draw);
    Chain_Remove(&m_Elems.draw);
    Chain_Remove(&m_Elems.calc);
}

void ExAttack_Reset(void)
{
    for (int32_t i = 0; i < EX_ATTACK_COUNT; i++) {
        EX_ATTACK *const attack = &m_State.attacks[i];
        if (attack->active) {
            M_Free(attack);
            memset(attack, 0, sizeof(*attack));
        }
    }
    memset(m_State.drawn_counts, 0, sizeof(m_State.drawn_counts));
}
