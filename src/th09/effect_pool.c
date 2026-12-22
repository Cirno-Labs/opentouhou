#include "th09/effect_pool.h"

#include "th09/anm.h"
#include "th09/bullet_pool.h"
#include "th09/enemy/pool.h"
#include "th09/game_time.h"
#include "th09/gui.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/sound.h"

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
// Parts between one effect's fans and strips, of at most 32 quads each.
#define M_PART_STRIDE 0x20
#define M_SIDE_SLOTS (EFFECT_SIDE_COUNT + EFFECT_SIDE_RESERVED_COUNT + 1)
#define M_SHARED_SLOTS (EFFECT_SHARED_COUNT + EFFECT_SHARED_RESERVED_COUNT + 1)

typedef struct {
    int32_t script; // in etama.anm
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

// Returns the side that a sent effect of type comes from.
static SIDE_ID M_SentFrom(const int8_t type)
{
    return (SIDE_ID)((type - EFFECT_SEND_BULLET) % 2);
}

// Sets tangent to a random direction, 64 to 320 long. The original draws
// the length first, as it evaluates arguments from the right.
static void M_RandomTangent(VEC3 *const tangent)
{
    const float length = Random_F32InRange(256.0f) + 64.0f;
    const float angle = Random_F32SignedInRange(MATH_PI);
    X87_SinCosScale(angle, length, &tangent->x, &tangent->y);
}

static void M_InitSend(EFFECT *const effect)
{
    const SIDE_ID to = (SIDE_ID)(1 - M_SentFrom(effect->type));
    effect->send.start = effect->pos;
    effect->send.end = Playfield_ToScreen(to, effect->velocity);
    M_RandomTangent(&effect->send.start_tangent);
    M_RandomTangent(&effect->send.end_tangent);
    effect->send.frames = Random_F32InRange(100.0f) + 60.0f;
}

// Moves a sent effect along its curve. Returns false once the curve ends.
static bool M_FollowCurve(EFFECT *const effect)
{
    const float frames = Timer_GetFloat(&effect->timer);
    if (frames >= effect->send.frames) {
        return false;
    }
    const float t = frames / effect->send.frames;
    const float f00 = (2.0f * t + 1.0f) * (t - 1.0f) * (t - 1.0f);
    const float f01 = (3.0f - 2.0f * t) * t * t;
    const float f10 = (1.0f - t) * (1.0f - t) * t;
    const float f11 = (t - 1.0f) * t * t;
    const VEC3 start = effect->send.start;
    const VEC3 end = effect->send.end;
    const VEC3 out = effect->send.start_tangent;
    const VEC3 in = effect->send.end_tangent;
    // The original adds the terms last to first.
    effect->pos.x = f11 * in.x + f01 * end.x + f10 * out.x + f00 * start.x;
    effect->pos.y = f11 * in.y + f01 * end.y + f10 * out.y + f00 * start.y;
    return true;
}

// Fires the bullet that a sent effect carries at its target, aimed at the
// player there two times in three, else falling.
static void M_FireSentBullet(const EFFECT *const effect)
{
    const EFFECT_SEND *const load = &effect->send.load;
    const SIDE_ID to = (SIDE_ID)(1 - load->from);
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = effect->velocity;
    shooter.type = load->sprite;
    if (load->sent_count >= 2 && Random_U32InRange(5) == 0) {
        shooter.type = 3;
    }
    shooter.color = load->color;
    shooter.aim = BULLET_AIM_FAN;
    shooter.columns = 1;
    shooter.rows = 1;
    if (shooter.type == 3) {
        shooter.angle1 = Random_F32SignedInRange(0.1308997f) + MATH_HALF_PI;
    } else if (Random_U32InRange(3) != 0) {
        shooter.color = 5;
        shooter.aim = BULLET_AIM_FAN_AT_PLAYER;
        shooter.angle1 = Random_F32SignedInRange(0.22439948f);
    } else {
        shooter.color = 3;
        shooter.angle1 =
            Random_F32SignedInRange(MATH_PI_RATIO(1, 12)) + MATH_HALF_PI;
    }
    shooter.speed1 = Random_F32SignedInRange(0.4f) + load->speed;
    if (g_Session->run.characters[to] == CHARACTER_AYA) {
        shooter.speed1 *= 0.93f;
    }
    if (shooter.type == 3) {
        shooter.speed1 += 0.3f;
    }
    const float max_speed = (float)g_Session->rank.value * 0.1f + 3.0f;
    if (shooter.speed1 >= max_speed) {
        shooter.speed1 = max_speed;
    } else if (shooter.speed1 < 0.8f) {
        shooter.speed1 = 0.8f;
    }
    shooter.sent_count = (int8_t)(load->sent_count + 1);
    shooter.flags = BULLET_FLAG_SPAWN_2;
    BulletPool_FirePattern(to, BULLET_SET_ATTACK, &shooter);
}

static bool M_SendBullet(EFFECT *const effect)
{
    EFFECT_SEND *const load = &effect->send.load;
    if (load->wait != 0.0f) {
        effect->hidden = true;
        if (Timer_GetFloat(&effect->timer) >= load->wait) {
            // The original pans by the side of the pool, which is never P1.
            Sound_PlayEffectPanned(SOUND_EFFECT_ERASE, SOUND_SIDE_PAN);
            load->wait = 0.0f;
            Timer_Set(&effect->timer, 0);
            effect->hidden = false;
        }
        return true;
    }
    if (M_FollowCurve(effect)) {
        return true;
    }
    if (!g_Gui->round.decided) {
        M_FireSentBullet(effect);
    }
    return false;
}

// Lands the spirit that a sent effect carries at its target once the
// curve ends, as an enemy of its subroutine and level.
static bool M_SendSpirit(EFFECT *const effect)
{
    if (M_FollowCurve(effect)) {
        return true;
    }
    const EFFECT_SEND *const load = &effect->send.load;
    EnemyPool_SpawnSpirit(
        (SIDE_ID)(1 - load->from), load->sprite, load->color, effect->velocity,
        load->speed);
    return false;
}

// The colors of the focus areas: their center and rim, or the middle and
// edges of a band.
#define M_FOCUS_CENTER 0x40600040
#define M_FOCUS_RIM 0x70600040
#define M_SECTOR_CENTER 0x30600040
#define M_SECTOR_RIM 0x50600040
#define M_PENTAGRAM_CENTER 0x20600040
#define M_GOLDEN 1.618f
#define M_PETAL_RADIUS 24.0f
#define M_PETAL_COUNT 6

// How much each focus area's radius grows a frame, and up to what.
typedef struct {
    float step;
    float max;
} M_GROWTH;

static const M_GROWTH m_Growths[EFFECT_TYPE_COUNT] = {
    [EFFECT_FOCUS_CIRCLE] = { 4.0f, 96.0f },
    [18] = { 0.7f, 144.0f },
    [24] = { 8.0f, 48.0f },
    [25] = { 4.0f, 56.0f },
    [EFFECT_FOCUS_TWIN_ARCS] = { 8.0f, 112.0f },
    [EFFECT_FOCUS_BAND] = { 0.5f, 16.0f },
    [28] = { 8.0f, 320.0f },
    [EFFECT_FOCUS_PETALS] = { 4.0f, 48.0f },
    [EFFECT_FOCUS_PENTAGRAM] = { 6.0f, 128.0f },
    [33] = { 16.0f, 96.0f },
    [36] = { 0.5f, 24.0f },
    [37] = { 0.5f, 8.0f },
};

// The petals' turns from the first, a sixth of a turn apart.
static const float m_PetalTurns[M_PETAL_COUNT - 1] = {
    MATH_PI_RATIO(1, 3), MATH_PI_RATIO(2, 3), MATH_PI,
    MATH_PI_RATIO(4, 3), MATH_PI_RATIO(5, 3),
};

static void M_FollowPlayer(EFFECT *const effect)
{
    effect->pos = g_Players[effect->side].pos;
}

static bool M_PlayerAura(EFFECT *const effect)
{
    M_FollowPlayer(effect);
    return true;
}

static void M_InitFocus(EFFECT *const effect)
{
    effect->origin = effect->pos;
    effect->angle = effect->velocity.x;
    effect->ring.width = effect->velocity.z;
    effect->ring.segments = 0x20;
    effect->radius = 16.0f;
}

static void M_InitFocusCone(EFFECT *const effect)
{
    M_InitFocus(effect);
    effect->spread = 0.01f;
}

// Returns the angle that faces away from the last move of the player of
// side.
static float M_AwayFromMove(const SIDE_ID side)
{
    return Angle_AddNormalize(g_Players[side].move.angle, MATH_PI);
}

static void M_InitFocusSector(EFFECT *const effect)
{
    effect->origin = effect->pos;
    effect->angle = M_AwayFromMove(effect->side);
    effect->ring.width = effect->velocity.z;
    effect->ring.segments = 0x10;
    effect->radius = 160.0f;
}

static void M_InitFocusSectorUp(EFFECT *const effect)
{
    M_InitFocusSector(effect);
    effect->radius = 128.0f;
    effect->angle = -MATH_HALF_PI;
}

static void M_InitFocusBand(EFFECT *const effect)
{
    M_InitFocus(effect);
    effect->radius = 0.0f;
}

static void M_InitFocusPetals(EFFECT *const effect)
{
    M_InitFocus(effect);
    effect->angle = 0.0f;
    effect->radius = 32.0f;
}

static void M_InitFocusPentagram(EFFECT *const effect)
{
    M_InitFocus(effect);
    effect->angle = -MATH_HALF_PI;
}

static void M_InitFocusFlash(EFFECT *const effect)
{
    M_InitFocus(effect);
    effect->radius = 640.0f;
}

// Grows the radius by the type's growth and follows the player.
static void M_Grow(EFFECT *const effect)
{
    const M_GROWTH *const growth = &m_Growths[effect->type];
    if (effect->radius < growth->max) {
        effect->radius += growth->step;
    }
    M_FollowPlayer(effect);
}

// Turns the angle by share of the shorter way to face away from the
// player's last move.
static void M_TurnAway(EFFECT *const effect, const float share)
{
    const float target = M_AwayFromMove(effect->side);
    float delta = target - effect->angle;
    if (target > effect->angle) {
        if (delta > MATH_PI) {
            delta -= MATH_TWO_PI;
        }
    } else if (delta < -MATH_PI) {
        delta += MATH_TWO_PI;
    }
    effect->angle = Angle_AddNormalize(effect->angle, delta * share);
}

static bool M_FocusGrow(EFFECT *const effect)
{
    M_Grow(effect);
    return true;
}

static bool M_FocusRaised(EFFECT *const effect)
{
    M_Grow(effect);
    effect->pos.y -= effect->radius * 1.5f;
    return true;
}

static bool M_FocusCone(EFFECT *const effect)
{
    if (effect->timer.current >= 30 && effect->spread < 0.08f) {
        effect->spread += 0.001f;
    }
    M_FollowPlayer(effect);
    return true;
}

static bool M_FocusSector(EFFECT *const effect)
{
    if (effect->spread < MATH_HALF_PI) {
        effect->spread += 0.05235988f;
    }
    M_FollowPlayer(effect);
    M_TurnAway(effect, 0.25f);
    return true;
}

static bool M_FocusSectorUp(EFFECT *const effect)
{
    if (effect->spread < MATH_HALF_PI) {
        effect->spread += 0.031415928f;
    }
    M_FollowPlayer(effect);
    effect->angle = -MATH_HALF_PI;
    return true;
}

static bool M_FocusTwinArcs(EFFECT *const effect)
{
    M_Grow(effect);
    M_TurnAway(effect, 0.125f);
    return true;
}

static bool M_FocusTwinArcsAhead(EFFECT *const effect)
{
    M_Grow(effect);
    effect->angle = 0.0f;
    return true;
}

static bool M_FocusPetals(EFFECT *const effect)
{
    M_Grow(effect);
    effect->angle = Angle_AddNormalize(effect->angle, 0.05235988f);
    return true;
}

// Leans the pentagram towards -2pi / 3 or -pi / 3 as the player moves left
// or right, and back up while the player does not move across.
static bool M_FocusPentagram(EFFECT *const effect)
{
    M_Grow(effect);
    const float across = g_Players[effect->side].move.delta.x;
    if (across < 0.0f) {
        effect->angle += (-MATH_PI_RATIO(2, 3) - effect->angle) * 0.02f;
    } else if (across > 0.0f) {
        effect->angle += (-MATH_PI_RATIO(1, 3) - effect->angle) * 0.02f;
    } else {
        effect->angle += (-MATH_HALF_PI - effect->angle) * 0.05f;
    }
    return true;
}

static bool M_FocusFlash(EFFECT *const effect)
{
    effect->hidden = effect->radius <= 0.0f;
    if (!effect->hidden) {
        effect->radius -= 32.0f;
    }
    M_FollowPlayer(effect);
    return true;
}

// Returns a vertex at pos in side's play area.
static ANM_FAN_VERTEX M_FanVertex(
    const SIDE_ID side, const VEC3 pos, const uint32_t color)
{
    return (ANM_FAN_VERTEX) { Playfield_ToScreen(side, pos), color };
}

// Returns a vertex at angle, distance out from center.
static ANM_FAN_VERTEX M_RimVertex(
    const SIDE_ID side, const VEC3 center, const float angle,
    const float distance, const uint32_t color)
{
    VEC3 pos = {};
    X87_SinCosScale(angle, distance, &pos.x, &pos.y);
    return M_FanVertex(side, Vec3_Add(pos, center), color);
}

// Fills count + 1 vertices with a fan of count rim vertices around center,
// from angle on in steps of step.
static void M_FillCircleFan(
    const SIDE_ID side, ANM_FAN_VERTEX *const vertices, const VEC3 center,
    const float radius, float angle, const float step, const int32_t count)
{
    vertices[0] = M_FanVertex(side, center, M_FOCUS_CENTER);
    for (int32_t i = 1; i <= count; i++) {
        if (angle >= MATH_PI) {
            angle -= MATH_TWO_PI;
        }
        vertices[i] = M_RimVertex(side, center, angle, radius, M_FOCUS_RIM);
        angle += step;
    }
}

static void M_DrawFocusCircle(EFFECT *const effect, const ANM_DRAW *const draw)
{
    ANM_FAN_VERTEX vertices[0x21];
    const int32_t count = effect->ring.segments;
    const float step = MATH_TWO_PI / (float)(count - 1);
    M_FillCircleFan(
        effect->side, vertices, effect->pos, effect->radius, -MATH_PI, step,
        count);
    Anm_DrawColoredFan(&effect->vm, vertices, count + 1, draw);
}

// Draws a fan from 432 above the effect down to a half circle of radius
// 448, squeezed across by spread.
static void M_DrawFocusCone(EFFECT *const effect, const ANM_DRAW *const draw)
{
    ANM_FAN_VERTEX vertices[0x21];
    const int32_t count = effect->ring.segments;
    const float step = MATH_PI / (float)(count - 1);
    VEC3 top = effect->pos;
    top.y -= 432.0f;
    vertices[0] = M_FanVertex(effect->side, top, M_SECTOR_CENTER);
    float angle = 0.0f;
    for (int32_t i = 1; i <= count; i++) {
        VEC3 pos = {};
        X87_SinCosScale(angle, 448.0f, &pos.x, &pos.y);
        pos.x *= effect->spread;
        pos = Vec3_Add(pos, effect->pos);
        pos.y -= 432.0f;
        vertices[i] = M_FanVertex(effect->side, pos, M_SECTOR_RIM);
        angle += step;
    }
    Anm_DrawColoredFan(&effect->vm, vertices, count + 1, draw);
}

static void M_DrawFocusSector(EFFECT *const effect, const ANM_DRAW *const draw)
{
    ANM_FAN_VERTEX vertices[0x21];
    const int32_t count = effect->ring.segments;
    const float step = effect->spread / (float)(count - 1);
    vertices[0] = M_FanVertex(effect->side, effect->pos, M_SECTOR_CENTER);
    float angle = effect->angle - effect->spread * 0.5f;
    for (int32_t i = 1; i <= count; i++) {
        angle = Angle_AddNormalize(angle, 0.0f);
        vertices[i] = M_RimVertex(
            effect->side, effect->pos, angle, effect->radius, M_SECTOR_RIM);
        angle += step;
    }
    Anm_DrawColoredFan(&effect->vm, vertices, count + 1, draw);
}

// Fills count / 2 rim vertices from angle on, around center, and returns
// the angle after them.
static float M_FillArc(
    const EFFECT *const effect, ANM_FAN_VERTEX *const vertices,
    const VEC3 center, float angle, const float step)
{
    for (int32_t i = 0; i < effect->ring.segments / 2; i++) {
        if (angle >= MATH_PI) {
            angle -= MATH_TWO_PI;
        }
        VEC3 pos = {};
        X87_SinCosScale(angle, effect->radius, &pos.x, &pos.y);
        pos = Vec3_Add(pos, center);
        pos.z = 0.0f;
        vertices[i] = M_FanVertex(effect->side, pos, M_FOCUS_RIM);
        angle += step;
    }
    return angle;
}

// Draws two arcs of span each, centered offset radii either side of the
// effect across its angle, the first starting start past the angle and the
// second gap after the first ends.
static void M_DrawTwinArcs(
    const EFFECT *const effect, const ANM_DRAW *const draw, const float span,
    const float start, const float offset, const float gap)
{
    ANM_FAN_VERTEX vertices[0x21];
    const int32_t half = effect->ring.segments / 2;
    const float step = span / (float)(half - 1);
    const float across = Angle_AddNormalize(effect->angle, -MATH_HALF_PI);
    VEC3 shift = {};
    X87_SinCosScale(across, effect->radius * offset, &shift.x, &shift.y);
    vertices[0] = M_FanVertex(effect->side, effect->pos, M_FOCUS_CENTER);
    float angle = Angle_AddNormalize(effect->angle, start);
    angle = M_FillArc(
        effect, &vertices[1], Vec3_Add(effect->pos, shift), angle, step);
    angle = Angle_AddNormalize(angle, gap - step);
    M_FillArc(
        effect, &vertices[1 + half], Vec3_Sub(effect->pos, shift), angle, step);
    Anm_DrawColoredFan(&effect->vm, vertices, half * 2 + 1, draw);
}

static void M_DrawFocusTwinArcs(
    EFFECT *const effect, const ANM_DRAW *const draw)
{
    M_DrawTwinArcs(
        effect, draw, MATH_PI_RATIO(2, 3), MATH_PI_RATIO(1, 6), 0.5f,
        MATH_PI_RATIO(1, 3));
}

static void M_DrawFocusTwinArcsAhead(
    EFFECT *const effect, const ANM_DRAW *const draw)
{
    M_DrawTwinArcs(
        effect, draw, MATH_PI_RATIO(1, 3), MATH_PI_RATIO(1, 3), 0.8660254f,
        MATH_PI_RATIO(2, 3));
}

static void M_DrawFocusPetals(EFFECT *const effect, const ANM_DRAW *const draw)
{
    ANM_FAN_VERTEX vertices[0x21];
    const int32_t count = effect->ring.segments;
    const float step = MATH_TWO_PI / (float)(count - 1);
    M_FillCircleFan(
        effect->side, vertices, effect->pos, effect->radius, -MATH_PI, step,
        count);
    Anm_DrawColoredFan(&effect->vm, vertices, count + 1, draw);
    ANM_DRAW petal_draw = *draw;
    const int32_t petal_count = count / 2;
    const float petal_step = MATH_TWO_PI / (float)(petal_count - 1);
    for (int32_t i = 0; i < M_PETAL_COUNT; i++) {
        const float angle = i == 0
            ? effect->angle
            : Angle_AddNormalize(effect->angle, m_PetalTurns[i - 1]);
        VEC3 center = {};
        const float out = effect->radius + M_PETAL_RADIUS;
        X87_SinCosScale(angle, out, &center.x, &center.y);
        center = Vec3_Add(center, effect->pos);
        M_FillCircleFan(
            effect->side, vertices, center, M_PETAL_RADIUS, angle, petal_step,
            petal_count);
        petal_draw.part = draw->part + (uint32_t)(i + 1) * M_PART_STRIDE;
        Anm_DrawColoredFan(&effect->vm, vertices, petal_count + 1, &petal_draw);
    }
}

// Returns the inner corner of a pentagram between the points from and to.
static VEC3 M_InnerCorner(const VEC3 from, const VEC3 to)
{
    return Vec3_Add(Vec3_Scale(Vec3_Sub(from, to), 1.0f / M_GOLDEN), to);
}

// Draws a pentagram of radius about the effect, a point at its angle, as a
// fan from the center through its points and inner corners.
static void M_DrawFocusPentagram(
    EFFECT *const effect, const ANM_DRAW *const draw)
{
    VEC3 points[10] = {};
    float angle = effect->angle;
    for (int32_t i = 0; i < 10; i += 2) {
        if (i > 0) {
            angle = Angle_AddNormalize(angle, MATH_PI_RATIO(2, 5));
        }
        X87_SinCosScale(angle, effect->radius, &points[i].x, &points[i].y);
    }
    for (int32_t i = 1; i < 10; i += 2) {
        points[i] = M_InnerCorner(points[(i + 9) % 10], points[(i + 3) % 10]);
    }
    ANM_FAN_VERTEX vertices[12];
    vertices[0] = M_FanVertex(effect->side, effect->pos, M_PENTAGRAM_CENTER);
    for (int32_t i = 0; i <= 10; i++) {
        const VEC3 pos = Vec3_Add(points[i % 10], effect->pos);
        vertices[i + 1] = M_FanVertex(effect->side, pos, M_FOCUS_RIM);
    }
    Anm_DrawColoredFan(&effect->vm, vertices, 12, draw);
}

// Fills 6 vertices with a band: across from x - radius to x + radius when
// across, else down from y - radius to y + radius, over the whole play
// area, faint in the middle.
static void M_FillBand(
    const EFFECT *const effect, ANM_FAN_VERTEX *const vertices,
    const bool across)
{
    static const uint32_t colors[3] = {
        M_FOCUS_RIM,
        M_SECTOR_CENTER,
        M_FOCUS_RIM,
    };
    for (int32_t i = 0; i < 3; i++) {
        const float at = (float)(i - 1) * effect->radius;
        for (int32_t end = 0; end < 2; end++) {
            VEC3 pos = effect->pos;
            if (across) {
                pos.y += at;
                pos.x = end == 0 ? -144.0f : 144.0f;
            } else {
                pos.x += at;
                pos.y = end == 0 ? 0.0f : 448.0f;
            }
            vertices[i * 2 + end] = M_FanVertex(effect->side, pos, colors[i]);
        }
    }
}

static void M_DrawFocusBand(EFFECT *const effect, const ANM_DRAW *const draw)
{
    ANM_FAN_VERTEX vertices[6];
    M_FillBand(effect, vertices, effect->type == 36);
    Anm_DrawColoredStrip(&effect->vm, vertices, 6, draw);
    if (effect->type == 37) {
        M_FillBand(effect, vertices, true);
        ANM_DRAW second = *draw;
        second.part += M_PART_STRIDE;
        Anm_DrawColoredStrip(&effect->vm, vertices, 6, &second);
    }
}

// Opens the disc to 64 over 50 frames, easing out, then shakes the rings
// out further each frame for 30 frames and ends.
static bool M_Impact(EFFECT *const effect)
{
    if (!effect->impact.fading) {
        const float t = 1.0f - Timer_GetFloat(&effect->timer) * 0.02f;
        effect->impact.radius = (1.0f - t * t) * 64.0f;
        if (effect->timer.current >= 50) {
            effect->impact.fading = true;
            Timer_Set(&effect->timer, 0);
        }
        return true;
    }
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 0x20; j++) {
            const float frames = Timer_GetFloat(&effect->timer);
            effect->impact.shakes[i][j] = Random_F32SignedInRange(frames);
        }
    }
    return effect->timer.current < 30;
}

// Draws the red disc, then its first ring, or all four once it fades. Each
// ring goes on round from where the one before ended.
static void M_DrawImpact(EFFECT *const effect, const ANM_DRAW *const draw)
{
    const float step = 0.2026834f;
    uint8_t alpha = 0xff;
    if (effect->impact.fading) {
        alpha = (uint8_t)(0xff - effect->timer.current * 0xff / 50);
    }
    const uint32_t red = ((uint32_t)alpha << 24) | 0xff0000u;
    const uint32_t white = ((uint32_t)alpha << 24) | 0xffffffu;
    ANM_FAN_VERTEX vertices[0x21];
    vertices[0] = M_FanVertex(
        effect->side, effect->pos, ((uint32_t)(alpha / 4) << 24) | 0xff0000u);
    float angle = -MATH_PI;
    for (int32_t i = 1; i <= 0x20; i++) {
        if (angle >= MATH_PI) {
            angle -= MATH_TWO_PI;
        }
        vertices[i] = M_RimVertex(
            effect->side, effect->pos, angle, effect->impact.radius, red);
        angle += step;
    }
    Anm_DrawColoredFan(&effect->vm, vertices, 0x21, draw);
    ANM_DRAW ring_draw = *draw;
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 0x20; j++) {
            if (angle >= MATH_PI) {
                angle -= MATH_TWO_PI;
            }
            const float out =
                effect->impact.shakes[i][j] + effect->impact.radius;
            vertices[j] =
                M_RimVertex(effect->side, effect->pos, angle, out, white);
            angle += step;
        }
        ring_draw.part = draw->part + (uint32_t)(i + 1) * M_PART_STRIDE;
        Anm_DrawColoredLineStrip(&effect->vm, vertices, 0x20, &ring_draw);
        if (!effect->impact.fading) {
            break;
        }
        angle += 0.05067085f;
    }
}

static void M_InitShotSource(EFFECT *const effect)
{
    ANM_VM *const vm = &effect->vm;
    Anm_StartScript(vm, PLAYER_FIRST_SPRITE(effect->side) + 7);
    vm->z_write_off = true;
    vm->pos_offset = (VEC3) {};
}

static bool M_ShotSource(EFFECT *const effect)
{
    Player_FireShots(effect->side, effect->timer.current, 2);
    return true;
}

static const M_TYPE m_Types[EFFECT_TYPE_COUNT] = {
    [0] = { 28, nullptr, nullptr, nullptr },
    [EFFECT_SEND_BULLET] = { 33, M_InitSend, M_SendBullet, nullptr },
    [2] = { 34, M_InitSend, M_SendBullet, nullptr },
    [EFFECT_SEND_SPIRIT] = { 35, M_InitSend, M_SendSpirit, nullptr },
    [4] = { 36, M_InitSend, M_SendSpirit, nullptr },
    [5] = { 32, nullptr, nullptr, nullptr },
    [EFFECT_RING] = { 86, M_InitRing, M_Ring, M_DrawRing },
    [EFFECT_PLAYER_AURA] = { 63, nullptr, M_PlayerAura, nullptr },
    [8] = { 87, M_InitRing, M_Ring, M_DrawRing },
    [9] = { 85, nullptr, nullptr, nullptr },
    [EFFECT_FOCUS_CIRCLE] = {
        88, M_InitFocus, M_FocusGrow, M_DrawFocusCircle,
    },
    [EFFECT_MOVE_OUT] = { 89, M_InitMoveOut, nullptr, nullptr },
    [12] = { 90, M_InitMoveOut, nullptr, nullptr },
    [13] = { 91, M_InitRing, M_Ring, M_DrawRing },
    [14] = { 92, M_InitRing, M_Ring, M_DrawRing },
    [15] = { 93, M_InitRing, M_Ring, M_DrawRing },
    [EFFECT_FOCUS_CONE] = {
        88, M_InitFocusCone, M_FocusCone, M_DrawFocusCone,
    },
    [EFFECT_FOCUS_SECTOR] = {
        88, M_InitFocusSector, M_FocusSector, M_DrawFocusSector,
    },
    [18] = { 88, M_InitFocus, M_FocusGrow, M_DrawFocusCircle },
    [19] = { 53, nullptr, nullptr, nullptr },
    [20] = { 28, nullptr, nullptr, nullptr },
    [21] = { 29, nullptr, nullptr, nullptr },
    [22] = { 30, nullptr, nullptr, nullptr },
    [23] = { 31, nullptr, nullptr, nullptr },
    [24] = { 88, M_InitFocus, M_FocusGrow, M_DrawFocusCircle },
    [25] = { 88, M_InitFocus, M_FocusRaised, M_DrawFocusCircle },
    [EFFECT_FOCUS_TWIN_ARCS] = {
        88, M_InitFocus, M_FocusTwinArcs, M_DrawFocusTwinArcs,
    },
    [EFFECT_FOCUS_BAND] = {
        88, M_InitFocusBand, M_FocusGrow, M_DrawFocusBand,
    },
    [28] = {
        88, M_InitFocus, M_FocusTwinArcsAhead, M_DrawFocusTwinArcsAhead,
    },
    [EFFECT_FOCUS_PETALS] = {
        88, M_InitFocusPetals, M_FocusPetals, M_DrawFocusPetals,
    },
    [EFFECT_FOCUS_SECTOR_UP] = {
        88, M_InitFocusSectorUp, M_FocusSectorUp, M_DrawFocusSector,
    },
    [EFFECT_FOCUS_PENTAGRAM] = {
        88, M_InitFocusPentagram, M_FocusPentagram, M_DrawFocusPentagram,
    },
    [EFFECT_FOCUS_FLASH] = {
        88, M_InitFocusFlash, M_FocusFlash, M_DrawFocusCircle,
    },
    [33] = { 88, M_InitFocus, M_FocusGrow, M_DrawFocusCircle },
    [EFFECT_IMPACT] = { 88, M_InitFocus, M_Impact, M_DrawImpact },
    [EFFECT_SHOT_SOURCE] = { 88, M_InitShotSource, M_ShotSource, nullptr },
    [36] = { 88, M_InitFocusBand, M_FocusGrow, M_DrawFocusBand },
    [37] = { 88, M_InitFocusBand, M_FocusGrow, M_DrawFocusBand },
};

static CHAIN_STATUS M_Update(void *const arg)
{
    M_POOL *const pool = arg;
    if (Session_IsHeld() || g_Session->match.frozen[SIDE_P1]) {
        return CHAIN_CONTINUE;
    }
    Playfield_SetCamera((SIDE_ID)(pool - m_Pools));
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
        if (effect->hidden) {
            continue;
        }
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
    ASSERT(type >= 0 && type < EFFECT_TYPE_COUNT);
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

EFFECT *EffectPool_Send(
    const EFFECT_TYPE type, const VEC3 pos, const VEC3 target,
    const EFFECT_SEND *const send)
{
    const EFFECT_TYPE sent = (EFFECT_TYPE)(type + send->from);
    EFFECT *const effect =
        M_Spawn(SIDE_SHARED, sent, pos, target, 1, COLOR_WHITE);
    effect->send.load = *send;
    return effect;
}
