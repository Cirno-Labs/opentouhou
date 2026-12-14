#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/effect_pool.h"
#include "th08/player.h"
#include "th08/screen_effect.h"
#include "th08/sound.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/timer.h"

#define M_RING_COUNT 4
#define M_RING_INTERVAL 10 // frames between the rings
#define M_RING_FIRST_SLOT 4
#define M_NO_ITEM 6
#define M_CORE_SCRIPT (PLAYER_FIRST_SCRIPT + 0x15)
#define M_HALO_SCRIPT (PLAYER_FIRST_SCRIPT + 0x16)
#define M_BOMB_RING_SCRIPT (EFFECT_FIRST_SCRIPT + 0x58) // plus the ring
#define M_LAST_WORD_RING_SCRIPT (EFFECT_FIRST_SCRIPT + 0x5c) // plus the ring

// Holds how a ring closes: over frames, from radius 192 plus spread per
// ring to minus depth plus spread per ring, at which frame it leaves its
// four hitboxes dealing 60 for hitbox_frames, every interval frames, and
// its four hit areas for area_frames.
typedef struct {
    int32_t segments;
    float width;
    int32_t frames;
    float spread;
    float turn; // each frame, one way for even rings and the other for odd
    int32_t hitbox_frames;
    int32_t interval;
    int32_t area_frames;
    uint32_t flash;
    bool shake;
} M_RING;

// Holds the angle that each ring starts from.
static const float m_RingAngles[M_RING_COUNT] = {
    MATH_QUARTER_PI,
    MATH_PI_RATIO(3, 8),
    MATH_HALF_PI,
    // raw pi: 5/8 of the float pi, an ulp above 5/8 pi.
    1.9634955f,
};

static const M_RING m_BombRing = {
    .segments = 0x2c,
    .width = 4.0f,
    .frames = 40,
    .spread = 0.0f,
    .turn = 0.0f,
    .hitbox_frames = 70,
    .interval = 4,
    .area_frames = 100,
    .flash = 0x8ff08080u,
    .shake = false,
};

static const M_RING m_LastWordRing = {
    .segments = 0x36,
    .width = 6.0f,
    .frames = 50,
    .spread = 32.0f,
    .turn = 0.03926991f,
    .hitbox_frames = 100,
    .interval = 2,
    .area_frames = 150,
    .flash = 0x8f6060f0u,
    .shake = true,
};

// Returns the ring of the running bomb that effect is, from 0.
static int32_t M_RingIndex(const EFFECT *const effect)
{
    for (int32_t i = 0; i < M_RING_COUNT - 1; i++) {
        if (g_Bomb->parts[i].effect == effect) {
            return i;
        }
    }
    return M_RING_COUNT - 1;
}

// Lays four boxes along the square in the ring, turned along its sides,
// each a hitbox dealing 60 and a hit area.
static void M_Strike(const EFFECT *const effect, const M_RING *const ring)
{
    if (ring->shake) {
        ScreenEffect_Shake(16, 8, 0);
    }
    ScreenEffect_Flash(8, 1, ring->flash);
    float angle = effect->angle + MATH_QUARTER_PI;
    const float spread = effect->radius * 0.70710671f;
    for (int32_t i = 0; i < M_RING_COUNT; i++) {
        if (angle >= MATH_PI) {
            angle -= MATH_TWO_PI;
        }
        VEC3 pos = { 0.0f, 0.0f, 0.0f };
        X87_SinCosScale(angle, spread, &pos.x, &pos.y);
        pos = Vec3_Add(pos, effect->origin);
        const float width = effect->ring.width * 4.0f;
        PLAYER_AREA *const hitbox = Player_AddBombHitbox(
            pos, spread * 8.0f, width, 60, ring->hitbox_frames);
        hitbox->damage_interval = ring->interval;
        hitbox->angle = Angle_AddNormalize(angle, MATH_HALF_PI);
        angle = hitbox->angle;
        PLAYER_AREA *const area = Player_AddHitArea(
            pos, spread * 4.0f, width, M_NO_ITEM, ring->area_frames);
        area->angle = angle;
    }
}

// Closes the ring in to the player, then strikes.
static bool M_UpdateRing(EFFECT *const effect, const M_RING *const ring)
{
    const int32_t index = M_RingIndex(effect);
    if (ring->turn != 0.0f) {
        const float turn = (index & 1) != 0 ? ring->turn : -ring->turn;
        effect->angle = Angle_AddNormalize(effect->angle, turn);
    }
    if (effect->timer.current < ring->frames) {
        const float frame = Timer_GetFloat(&effect->timer);
        const float t = 1.0f - frame / (float)ring->frames;
        const float offset = (float)index * ring->spread;
        const float depth = offset + 384.0f;
        effect->ring.width = 88.0f - frame * 80.0f / (float)ring->frames;
        effect->radius = offset + 192.0f - depth * t * t;
        effect->ring.segments--;
    } else if (effect->timer.current == ring->frames) {
        M_Strike(effect, ring);
    }
    return true;
}

static bool M_UpdateBombRing(EFFECT *const effect)
{
    return M_UpdateRing(effect, &m_BombRing);
}

static bool M_UpdateLastWordRing(EFFECT *const effect)
{
    return M_UpdateRing(effect, &m_LastWordRing);
}

// Spawns ring i at pos as a ring with the update of the bomb.
static EFFECT *M_SpawnRing(
    BOMB *const bomb, const int32_t i, const VEC3 pos,
    bool (*const update)(EFFECT *effect), const M_RING *const ring)
{
    const VEC3 velocity = { m_RingAngles[i], 1.0f, 4.0f };
    EFFECT *const effect = EffectPool_SpawnReservedMoving(
        EFFECT_RING, pos, velocity, M_RING_FIRST_SLOT + i, 0xffffffffu);
    effect->update = update;
    effect->ring.segments = ring->segments;
    effect->ring.width = ring->width;
    bomb->parts[i].effect = effect;
    return effect;
}

// Starts a ring at the player every 10 frames, with a hit area of radius
// 100 for area_frames (Last Word: some 40) and a hitbox dealing 70 every
// 5 frames for 40.
static void M_AddRing(
    BOMB *const bomb, const int32_t i, const VEC3 pos,
    bool (*const update)(EFFECT *effect), const M_RING *const ring,
    const int32_t area_frames, const int32_t script)
{
    Player_AddHitAreaCircle(
        bomb->player_pos, 100.0f, 1.0f, area_frames, M_NO_ITEM);
    PLAYER_AREA *const hitbox =
        Player_AddBombHitboxCircle(bomb->player_pos, 100.0f, 1.0f, 70, 40);
    hitbox->damage_interval = 5;
    EFFECT *const effect = M_SpawnRing(bomb, i, pos, update, ring);
    if (i != 0) {
        Anm_StartScript(&effect->vm, script + i);
    }
    bomb->parts[i].pos = bomb->player_pos;
}

// Closes four rings in on the player, one every 10 frames, each striking
// with four hitboxes along a square 40 frames after it starts.
static void M_UpdateBomb(BOMB *const bomb)
{
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 150, 200);
        Sound_PlayEffect(SOUND_EFFECT_GUN);
        bomb->parts[0].pos = bomb->player_pos;
        M_AddRing(
            bomb, 0, bomb->parts[0].pos, M_UpdateBombRing, &m_BombRing, 40, 0);
    }
    for (int32_t i = 1; i < M_RING_COUNT; i++) {
        if (Bomb_HasTickedTo(bomb, i * M_RING_INTERVAL)) {
            M_AddRing(
                bomb, i, bomb->player_pos, M_UpdateBombRing, &m_BombRing, 40,
                M_BOMB_RING_SCRIPT);
        }
    }
    Anm_Step(&bomb->parts[0].vms[0]);
    Anm_Step(&bomb->parts[0].vms[1]);
}

static void M_DrawBomb(BOMB *const bomb, const ANM_DRAW *const draw)
{
    Bomb_Tint(bomb, 0x80404040u);
}

// Closes four wider rings in, turning, each striking 50 frames after it
// starts, around a core and halo at the player's start.
static void M_UpdateLastWord(BOMB *const bomb)
{
    BOMB_PART *const core = &bomb->parts[0];
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 250, 300);
        Sound_PlayEffect(SOUND_EFFECT_GUN);
        core->pos = bomb->player_pos;
        Anm_StartScript(&core->vms[0], M_CORE_SCRIPT);
        Anm_StartScript(&core->vms[1], M_HALO_SCRIPT);
        M_AddRing(
            bomb, 0, core->pos, M_UpdateLastWordRing, &m_LastWordRing, 100, 0);
    }
    for (int32_t i = 1; i < M_RING_COUNT; i++) {
        if (Bomb_HasTickedTo(bomb, i * M_RING_INTERVAL)) {
            M_AddRing(
                bomb, i, core->pos, M_UpdateLastWordRing, &m_LastWordRing,
                i == 1 ? 40 : 100, M_LAST_WORD_RING_SCRIPT);
        }
    }
    Anm_Step(&core->vms[0]);
    Anm_Step(&core->vms[1]);
}

static void M_DrawLastWord(BOMB *const bomb, const ANM_DRAW *const draw)
{
    BOMB_PART *const core = &bomb->parts[0];
    Bomb_Tint(bomb, 0x802020d0u);
    Bomb_Place(&core->vms[0], core->pos);
    core->vms[0].pos.z = 0.01f;
    Anm_Draw(&core->vms[0], draw);
    Bomb_Place(&core->vms[1], core->pos);
    Anm_Draw(&core->vms[1], draw);
}

const BOMB_STRATEGY g_BombYukari = {
    .bomb = {
        .update = M_UpdateBomb,
        .draw = M_DrawBomb,
        .name = STRING_BOMB_YUKARI,
    },
    .last_word = {
        .update = M_UpdateLastWord,
        .draw = M_DrawLastWord,
        .name = STRING_BOMB_YUKARI_LAST_WORD,
        .banner_sprite = 1,
    },
    .face = 1,
};
