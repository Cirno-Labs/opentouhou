#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/effect_pool.h"
#include "th08/player.h"
#include "th08/screen_effect.h"
#include "th08/sound.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "stg/timer.h"

#define M_CARRY_FRAMES 60 // of the doll flying to the middle
#define M_CARRY_TURN -MATH_PI_RATIO(1, 10)
#define M_FLARE_INTERVAL 4
#define M_BURST_INTERVAL 10
#define M_NO_ITEM 6
#define M_EFFECT_FLARE EFFECT_RING_FULL
#define M_EFFECT_BURST (EFFECT_BOMB_RING + 4)

// Holds when a doll bursts: at burst, ringed four times from bursts on
// every 10 frames, flashing color at flash, hidden from hide and back
// beside the player at back. The Last Word's burst sends rings to the
// corners instead of shaking the screen.
typedef struct {
    bool last_word;
    int32_t burst;
    int32_t bursts;
    int32_t flash;
    uint32_t flash_color;
    int32_t hide;
    int32_t back;
} M_DOLL;

static const M_DOLL m_BombDoll = {
    .last_word = false,
    .burst = 90,
    .bursts = 100,
    .flash = 150,
    .flash_color = COLOR_ARGB(0x8f, 0xff, 0xff, 0xff),
    .hide = 150,
    .back = 209,
};

static const M_DOLL m_LastWordDoll = {
    .last_word = true,
    .burst = 120,
    .bursts = 130,
    .flash = 180,
    .flash_color = COLOR_WHITE,
    .hide = 128,
    .back = 229,
};

// Holds the colors of the rings that gather on the doll, every 4 frames
// from frame 60.
static const uint32_t m_FlareColors[] = {
    0xffffffffu, 0xffffd0d0u, 0xffffb0b0u, 0xffff8080u, 0xffff4040u,
};

// Holds the colors of the rings that follow the burst, every 10 frames.
static const uint32_t m_BurstColors[] = {
    0xffffffffu,
    0xffffd0d0u,
    0xffff8080u,
    0xffff0000u,
};

// Holds where the Last Word's burst sends a ring to each corner, and in
// which color.
static const struct {
    VEC3 pos;
    uint32_t color;
} m_Corners[] = {
    { { 64.0f, 96.0f, 0.0f }, 0xff0000f0u },
    { { 64.0f, 352.0f, 0.0f }, 0xfff00000u },
    { { 320.0f, 352.0f, 0.0f }, 0xff00f000u },
    { { 320.0f, 96.0f, 0.0f }, 0xff00f0f0u },
};

// Returns the frames into the ring that effect is, eased out from 0 to 1
// over 40 frames, and beyond.
static float M_Spread(const EFFECT *const effect)
{
    const float left = 1.0f - Timer_GetFloat(&effect->timer) / 40.0f;
    return 1.0f - left * left;
}

// Widens a ring of 64 segments with 5 waves out to radius 256, then
// stretches it.
static bool M_UpdateWavyRing(EFFECT *const effect)
{
    const float t = M_Spread(effect);
    effect->radius = 256.0f * t;
    effect->ring.segments = 0x40;
    effect->ring.waves = 5.0f;
    effect->ring.turn = 0.0f;
    if (effect->timer.current < 40) {
        effect->ring.width = 8.0f;
    } else {
        effect->ring.radius_y = 64.0f * t;
        effect->ring.width += 2.0f;
    }
    return true;
}

// Widens an ellipse turned by turn out to radius 256 by 128, then
// thickens it.
static bool M_UpdateEllipse(EFFECT *const effect, const float turn)
{
    const float t = M_Spread(effect);
    effect->radius = 256.0f * t;
    effect->ring.segments = 0x30;
    effect->ring.radius_y = 128.0f * t;
    effect->ring.turn = turn;
    if (effect->timer.current < 40) {
        effect->ring.width = 8.0f;
    } else {
        effect->ring.width += 1.5f;
    }
    return true;
}

static bool M_UpdateRightEllipse(EFFECT *const effect)
{
    effect->ring.waves = 0.0f;
    return M_UpdateEllipse(effect, MATH_QUARTER_PI);
}

static bool M_UpdateLeftEllipse(EFFECT *const effect)
{
    return M_UpdateEllipse(effect, -MATH_QUARTER_PI);
}

// Widens an octagon out to radius 192.
static bool M_UpdateOctagon(EFFECT *const effect)
{
    effect->radius = 192.0f * M_Spread(effect);
    effect->ring.segments = 8;
    effect->ring.width = 8.0f;
    return true;
}

static void M_SpawnOctagon(const VEC3 pos, const uint32_t color)
{
    EffectPool_Spawn(M_EFFECT_BURST, pos, 1, color)->update = M_UpdateOctagon;
}

// Flies the doll from from to the middle of the play area over 60 frames,
// spinning, with a hit area and a hitbox dealing 40 of radius 32 on it.
static void M_Carry(
    const BOMB *const bomb, PLAYER_OPTION *const doll, const VEC3 from)
{
    const VEC3 middle = { 192.0f, 224.0f, 0.0f };
    float t = Timer_GetFloat(&bomb->timer) / (float)M_CARRY_FRAMES;
    t *= t;
    doll->pos = Vec3_Add(Vec3_Scale(Vec3_Sub(middle, from), t), from);
    doll->vm.rotation.z += M_CARRY_TURN;
    Player_AddHitAreaCircle(doll->pos, 32.0f, 0.0f, 0, M_NO_ITEM);
    Player_AddBombHitboxCircle(doll->pos, 32.0f, 0.0f, 40, 0);
}

// Bursts the doll in three rings.
static void M_Burst(const PLAYER_OPTION *const doll)
{
    Sound_PlayEffect(SOUND_EFFECT_SHOT_0_ALT);
    EffectPool_Spawn(EFFECT_BOMB_RING + 1, doll->pos, 1, 0xffffffffu)->update =
        M_UpdateWavyRing;
    EffectPool_Spawn(EFFECT_BOMB_RING + 2, doll->pos, 1, 0xffffffffu)->update =
        M_UpdateRightEllipse;
    EffectPool_Spawn(EFFECT_BOMB_RING + 3, doll->pos, 1, 0xffffffffu)->update =
        M_UpdateLeftEllipse;
}

// Strikes from the doll with a growing hit area and a hitbox dealing 70
// every 5 frames for 110.
static void M_Strike(const PLAYER_OPTION *const doll)
{
    Player_AddHitAreaCircle(doll->pos, 1.0f, 5.0f, 110, M_NO_ITEM);
    PLAYER_AREA *const hitbox =
        Player_AddBombHitboxCircle(doll->pos, 1.0f, 5.0f, 70, 110);
    hitbox->damage_interval = 5;
}

// Holds the doll in the middle after its flight, gathering rings on it,
// bursting it, and sending it back to the player at the end.
static void M_Hold(
    BOMB *const bomb, PLAYER_OPTION *const doll, const M_DOLL *const plan)
{
    doll->vm.rotation.z = 0.0f;
    doll->pos.x = 192.0f;
    doll->pos.y = 224.0f;
    if (bomb->timer.current >= plan->hide) {
        Anm_SetAlpha(&doll->vm, 0);
    }
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(m_FlareColors); i++) {
        const int32_t frame = M_CARRY_FRAMES + i * M_FLARE_INTERVAL;
        if (Bomb_HasTickedTo(bomb, frame)) {
            EffectPool_Spawn(M_EFFECT_FLARE, doll->pos, 1, m_FlareColors[i]);
        }
    }
    if (Bomb_HasTickedTo(bomb, plan->burst)) {
        M_Burst(doll);
        if (plan->last_word) {
            for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(m_Corners); i++) {
                M_SpawnOctagon(m_Corners[i].pos, m_Corners[i].color);
            }
        }
        M_Strike(doll);
        if (!plan->last_word) {
            ScreenEffect_Shake(24, 8, 0);
            ScreenEffect_Flash(8, 1, plan->flash_color);
        }
    }
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(m_BurstColors); i++) {
        const int32_t frame = plan->bursts + i * M_BURST_INTERVAL;
        if (Bomb_HasTickedTo(bomb, frame)) {
            M_SpawnOctagon(doll->pos, m_BurstColors[i]);
        }
    }
    if (Bomb_HasTickedTo(bomb, plan->flash)) {
        ScreenEffect_Flash(8, 1, plan->flash_color);
        ScreenEffect_Shake(24, 8, 0);
        Sound_PlayEffect(SOUND_EFFECT_KIRA_0);
    }
    if (Bomb_HasTickedTo(bomb, plan->back)) {
        doll->state = PLAYER_OPTION_STARTING;
        Timer_Set(&doll->timer, 0);
    }
}

static void M_Update(
    BOMB *const bomb, const M_DOLL *const plan, PLAYER_OPTION *const doll)
{
    if (bomb->timer.current < M_CARRY_FRAMES) {
        M_Carry(bomb, doll, bomb->parts[0].pos);
    } else {
        M_Hold(bomb, doll, plan);
    }
}

// Flies the doll to the middle of the play area, where it bursts in rings
// at frame 90.
static void M_UpdateBomb(BOMB *const bomb)
{
    PLAYER_OPTION *const doll = Player_GetBombOption(0);
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 210, 250);
        Sound_PlayEffect(SOUND_EFFECT_GUN);
        bomb->parts[0].pos = doll->pos;
        Sound_PlayEffect(SOUND_EFFECT_POWER_1);
    }
    M_Update(bomb, &m_BombDoll, doll);
}

static void M_DrawBomb(BOMB *const bomb, const ANM_DRAW *const draw)
{
    Bomb_Tint(bomb, 0x80404040u);
}

// Flies the doll from the player to the middle, where it bursts at frame
// 120 and sends a ring to each corner.
static void M_UpdateLastWord(BOMB *const bomb)
{
    PLAYER_OPTION *const doll = Player_GetBombOption(0);
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 230, 280);
        Sound_PlayEffect(SOUND_EFFECT_GUN);
        bomb->parts[0].pos = bomb->player_pos;
    }
    M_Update(bomb, &m_LastWordDoll, doll);
}

// Tints the stage blue, whitening the play area from frame 90 to 120 and
// keeping it pale to 220.
static void M_DrawLastWord(BOMB *const bomb, const ANM_DRAW *const draw)
{
    const GFX_RECT area = { 32, 16, 384, 448 };
    const int32_t frame = bomb->timer.current;
    if (frame < 90 || frame > 220) {
        Bomb_Tint(bomb, 0x802020d0u);
    } else if (frame <= 120) {
        const int32_t s = (frame - 90) * 0xd0 / 30;
        const uint32_t tint =
            COLOR_ARGB(0x80, s / 5 + 0xd0, s + 0x20, s + 0x20);
        Bomb_Tint(bomb, tint);
        const uint32_t alpha = (uint32_t)((frame - 90) * 0xff / 30);
        Anm_DrawRect(area, COLOR_ARGB(alpha, 0xff, 0xff, 0xff));
    } else {
        Anm_DrawRect(area, COLOR_ARGB(0x70, 0xff, 0xff, 0xff));
    }
}

const BOMB_STRATEGY g_BombAlice = {
    .bomb = {
        .update = M_UpdateBomb,
        .draw = M_DrawBomb,
        .name = STRING_BOMB_ALICE,
    },
    .last_word = {
        .update = M_UpdateLastWord,
        .draw = M_DrawLastWord,
        .name = STRING_BOMB_ALICE_LAST_WORD,
        .banner_sprite = 1,
    },
    .face = 1,
};
