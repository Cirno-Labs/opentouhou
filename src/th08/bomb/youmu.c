#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/effect_pool.h"
#include "th08/player.h"
#include "th08/screen_effect.h"
#include "th08/sound.h"

#include "core/base/color.h"
#include "core/math/common.h"
#include "stg/timer.h"

#define M_DIVE_FRAMES 40 // down to the bottom
#define M_DIVE_Y 416.0f
#define M_RING_FRAME 40
#define M_STRIKE_FRAME 70 // she cuts up to the top
#define M_STRIKE_Y 32.0f
#define M_CUT_Y 224.0f // the middle of the cuts, which span the play area
#define M_CUT_WIDTH 96.0f
#define M_CUT_HEIGHT 448.0f
#define M_CUT_STEP 32.0f // out from her, each wave
#define M_WAVE_INTERVAL 10
#define M_BACK_DELAY 20 // from the last wave to her return
#define M_BACK_FRAMES 30
#define M_FADE_START 100 // of the flash over the play area
#define M_FADE_FRAMES 60
#define M_NO_ITEM 6
#define M_EFFECT_CUT (EFFECT_BOMB_RING + 7)
#define M_CUT_RING_FRAMES 30 // flat, before it opens

// Holds a wave of two cuts, either side of her: what each deals and the
// flash that comes with them.
typedef struct {
    int32_t damage;
    uint32_t flash;
} M_WAVE;

// Holds how a bomb runs: its frames, the effects' color, the strike's
// first hitbox, what its second deals every 5 frames, the waves of cuts
// one every 10 frames after it, and the color of the flash over the play
// area.
typedef struct {
    int32_t duration;
    int32_t invulnerable_frames;
    uint32_t color;
    int32_t strike_damage;
    int32_t strike_frames;
    int32_t cut_damage;
    const M_WAVE *waves;
    int32_t wave_count;
    uint32_t flash_rgb;
} M_SLASH;

static const M_WAVE m_BombWaves[] = {
    { 100, 0xcfffffffu },
    { 100, 0xbfffffffu },
    { 80, 0x8fffffffu },
};

static const M_WAVE m_LastWordWaves[] = {
    { 100, 0xcfffffffu }, { 100, 0xafffffffu }, { 80, 0x8fffffffu },
    { 60, 0x6fffffffu },  { 50, 0x5fffffffu },  { 40, 0x5fffffffu },
};

static const M_SLASH m_BombSlash = {
    .duration = 220,
    .invulnerable_frames = 270,
    .color = COLOR_ARGB(0xff, 0x80, 0x80, 0xff),
    .strike_damage = 300,
    .strike_frames = 10,
    .cut_damage = 80,
    .waves = m_BombWaves,
    .wave_count = 3,
    .flash_rgb = 0xffffffu,
};

static const M_SLASH m_LastWordSlash = {
    .duration = 250,
    .invulnerable_frames = 300,
    .color = COLOR_ARGB(0xff, 0xff, 0x80, 0x80),
    .strike_damage = 500,
    .strike_frames = 0,
    .cut_damage = 100,
    .waves = m_LastWordWaves,
    .wave_count = 6,
    .flash_rgb = 0xff0000u,
};

// Opens a cut's ring: a flat ellipse of radius 192 for 30 frames, then
// its y radius and width grow over 30 more.
static bool M_UpdateCutRing(EFFECT *const effect)
{
    if (effect->timer.current < M_CUT_RING_FRAMES) {
        effect->radius = 192.0f;
        effect->ring.segments = 0x30;
        effect->ring.width = 3.0f;
        effect->ring.radius_y = 0.0001f;
        effect->ring.turn = MATH_HALF_PI;
    } else {
        const float frame = Timer_GetFloat(&effect->timer);
        float t = (frame - (float)M_CUT_RING_FRAMES) / 30.0f;
        t *= t;
        t *= t;
        effect->ring.radius_y = 192.0f * t + 0.0001f;
        effect->ring.width = 80.0f * t + 3.0f;
    }
    return true;
}

// Returns from from to to at t from 0 to 1, fast at first.
static VEC3 M_Ease(const VEC3 from, const VEC3 to, float t)
{
    t = 1.0f - t;
    t *= t;
    t = 1.0f - t;
    return Vec3_Add(Vec3_Scale(Vec3_Sub(to, from), t), from);
}

static void M_MovePlayer(BOMB *const bomb, const VEC3 pos)
{
    bomb->player_pos = pos;
    bomb->moves_player = true;
}

// Adds a cut at pos: a hit area for 60 frames, and a hitbox dealing
// damage every interval frames for 40.
static void M_AddCut(
    const VEC3 pos, const int32_t damage, const int32_t interval,
    const uint32_t color)
{
    Player_AddHitArea(pos, M_CUT_WIDTH, M_CUT_HEIGHT, M_NO_ITEM, 60);
    PLAYER_AREA *const hitbox =
        Player_AddBombHitbox(pos, M_CUT_WIDTH, M_CUT_HEIGHT, damage, 40);
    hitbox->damage_interval = interval;
    EffectPool_Spawn(M_EFFECT_CUT, pos, 1, color)->update = M_UpdateCutRing;
}

// Moves her to the top and cuts through her: a hit area for 60 frames, a
// hitbox for strike_frames and one dealing cut_damage every 5 frames for
// 60.
static void M_Strike(BOMB *const bomb, const M_SLASH *const slash)
{
    VEC3 pos = bomb->player_pos;
    pos.y = M_STRIKE_Y;
    M_MovePlayer(bomb, pos);
    pos.y = M_CUT_Y;
    ScreenEffect_Flash(8, 1, 0xefffffffu);
    Sound_PlayEffect(SOUND_EFFECT_SLASH);
    Player_AddHitArea(pos, M_CUT_WIDTH, M_CUT_HEIGHT, M_NO_ITEM, 60);
    Player_AddBombHitbox(
        pos, M_CUT_WIDTH, M_CUT_HEIGHT, slash->strike_damage,
        slash->strike_frames);
    PLAYER_AREA *const hitbox = Player_AddBombHitbox(
        pos, M_CUT_WIDTH, M_CUT_HEIGHT, slash->cut_damage, 60);
    hitbox->damage_interval = 5;
    EffectPool_Spawn(M_EFFECT_CUT, pos, 1, slash->color)->update =
        M_UpdateCutRing;
}

// Cuts wave i, 32 further out on each side than the wave before. After
// the last, keeps where she is to return from.
static void M_Cut(BOMB *const bomb, const M_SLASH *const slash, const int32_t i)
{
    const M_WAVE *const wave = &slash->waves[i];
    const float spread = (float)(i + 1) * M_CUT_STEP;
    VEC3 pos = bomb->player_pos;
    pos.y = M_CUT_Y;
    pos.x -= spread;
    M_AddCut(pos, wave->damage, 2, slash->color);
    pos.x += spread * 2.0f;
    M_AddCut(pos, wave->damage, 3, slash->color);
    ScreenEffect_Flash(8, 1, wave->flash);
    if (i == slash->wave_count - 1) {
        bomb->parts[0].pos = bomb->player_pos;
    }
}

// Holds her still and dives her to the bottom, strikes up to the top, cuts
// the waves out from her, then returns her to where she started.
// parts[0].pos keeps where she moves to or returns from.
static void M_Update(BOMB *const bomb, const M_SLASH *const slash)
{
    BOMB_PART *const part = &bomb->parts[0];
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, slash->duration, slash->invulnerable_frames);
        Sound_PlayEffect(SOUND_EFFECT_GUN);
        bomb->speed_scale = 0.0f;
        bomb->restarts_sprite = true;
        Sound_PlayEffect(SOUND_EFFECT_POWER_1);
        part->pos = bomb->player_pos;
        part->pos.y = M_DIVE_Y;
    }
    const int32_t frame = bomb->timer.current;
    const int32_t back =
        M_STRIKE_FRAME + slash->wave_count * M_WAVE_INTERVAL + M_BACK_DELAY;
    if (frame < M_DIVE_FRAMES) {
        const float t = Timer_GetFloat(&bomb->timer) / (float)M_DIVE_FRAMES;
        M_MovePlayer(bomb, M_Ease(bomb->start_pos, part->pos, t));
    } else if (Bomb_HasTickedTo(bomb, M_RING_FRAME)) {
        EffectPool_Spawn(EFFECT_RING_FULL, bomb->player_pos, 1, slash->color);
    } else if (Bomb_HasTickedTo(bomb, M_STRIKE_FRAME)) {
        M_Strike(bomb, slash);
    }
    for (int32_t i = 0; i < slash->wave_count; i++) {
        const int32_t wave_frame = M_STRIKE_FRAME + (i + 1) * M_WAVE_INTERVAL;
        if (Bomb_HasTickedTo(bomb, wave_frame)) {
            M_Cut(bomb, slash, i);
        }
    }
    if (frame >= back && frame < back + M_BACK_FRAMES) {
        const float t =
            (Timer_GetFloat(&bomb->timer) - (float)back) / (float)M_BACK_FRAMES;
        M_MovePlayer(bomb, M_Ease(part->pos, bomb->start_pos, t));
    } else if (Bomb_HasTickedTo(bomb, back + M_BACK_FRAMES)) {
        bomb->speed_scale = 1.0f;
    }
}

// Darkens the stage, and from the strike flashes the play area in
// flash_rgb, fading out from frame 100 to 160.
static void M_Draw(const BOMB *const bomb, const M_SLASH *const slash)
{
    Bomb_Tint(bomb, 0x80404040u);
    const int32_t frame = bomb->timer.current;
    if (frame < M_STRIKE_FRAME) {
        return;
    }
    Bomb_Tint(bomb, 0x80000030u);
    uint32_t alpha = 0xff;
    if (frame >= M_FADE_START + M_FADE_FRAMES) {
        return;
    }
    if (frame >= M_FADE_START) {
        alpha =
            (uint32_t)(0xff - (frame - M_FADE_START) * 0xff / M_FADE_FRAMES);
    }
    const GFX_RECT area = { 32, 16, 384, 448 };
    Anm_DrawRect(area, alpha << 24 | slash->flash_rgb);
}

static void M_UpdateBomb(BOMB *const bomb)
{
    M_Update(bomb, &m_BombSlash);
}

static void M_DrawBomb(BOMB *const bomb, const ANM_DRAW *const draw)
{
    M_Draw(bomb, &m_BombSlash);
}

static void M_UpdateLastWord(BOMB *const bomb)
{
    M_Update(bomb, &m_LastWordSlash);
}

static void M_DrawLastWord(BOMB *const bomb, const ANM_DRAW *const draw)
{
    M_Draw(bomb, &m_LastWordSlash);
}

const BOMB_STRATEGY g_BombYoumu = {
    .bomb = {
        .update = M_UpdateBomb,
        .draw = M_DrawBomb,
        .name = STRING_BOMB_YOUMU,
    },
    .last_word = {
        .update = M_UpdateLastWord,
        .draw = M_DrawLastWord,
        .name = STRING_BOMB_YOUMU_LAST_WORD,
    },
    .face = 0,
};
