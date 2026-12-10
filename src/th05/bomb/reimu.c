#include "th05/audio.h"
#include "th05/bomb.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

// Reimu: six trails of eight stars bounce down the playfield between two
// white columns, each dropping growing circles. Star positions are screen
// Q12.4; the heads carry the velocities.

#define TRAILS 6
#define NODES 8

// The first frame of the stars, and the last one that drops circles.
#define FIRST_FRAME 32
#define LAST_CIRCLE_FRAME 112

typedef struct {
    MATH16_VECTOR position;
    MATH16_VECTOR velocity;
} STAR;

static STAR m_Stars[TRAILS * NODES];

static const CLIP m_Screen = { 0, 0, 639, 399 };

// Returns node i, reading the stray word pair past the stars.
static MATH16_VECTOR M_Node(const BOMB_DRAW *const draw, const size_t i)
{
    return i < TRAILS * NODES ? m_Stars[i].position : draw->stray;
}

// Places the heads at random and aims them down. Each head is copied into
// seven nodes as it should be, but from node 7 + 4 * trail down, so the
// copies overwrite the next trail's nodes and miss the trail's own.
static void M_InitStars(void)
{
    for (size_t i = 0; i < TRAILS; i++) {
        STAR *const head = &m_Stars[i * NODES];
        head->position.x = Math16_Wrap(32 * 16 + Random_RingU16() % (320 * 16));
        head->position.y = (int16_t)(Random_RingU16() % (368 * 16));
        for (size_t node = 0; node < NODES - 1; node++) {
            m_Stars[NODES - 1 + i * 4 - node].position = head->position;
        }
        const int16_t speed = (int16_t)(160 + (Random_RingU16() & 127));
        const uint8_t offset = (uint8_t)(Random_RingU16() % 0x30 - 0x18);
        head->velocity = Math16_ToVector(speed, (uint8_t)(0x40 + offset));
    }
}

static void M_DrawStar(
    const BOMB_DRAW *const draw, const MATH16_VECTOR position,
    const uint8_t planes)
{
    const BOMB_ASSETS *const assets = draw->assets;
    Draw_PackedPatternErase(
        assets->patterns, BOMB_SHAPE_PATTERN - assets->first, position.x / 16,
        position.y / 16, 0, planes, true);
}

// Shifts each trail by one node, moves its head and bounces it off the
// columns, wraps it past the bottom and draws every second node. Trail i
// drops a circle on stage frames i modulo 8 at node 8 * i + 14.
static void M_UpdateStars(const BOMB_DRAW *const draw)
{
    if (draw->frame == FIRST_FRAME) {
        M_InitStars();
    }
    for (uint8_t i = 0; i < TRAILS; i++) {
        STAR *const trail = &m_Stars[i * NODES];
        for (size_t node = NODES - 1; node > 0; node--) {
            trail[node].position = trail[node - 1].position;
        }
        STAR *const head = &trail[0];
        head->position.x = Math16_Wrap(head->position.x + head->velocity.x);
        head->position.y = Math16_Wrap(head->position.y + head->velocity.y);
        if (head->position.x <= 32 * 16 || head->position.x >= 352 * 16) {
            head->velocity.x = Math16_Wrap(-head->velocity.x);
        }
        if (head->position.y >= 400 * 16) {
            head->position.y = Math16_Wrap(head->position.y - 400 * 16);
        }
        M_DrawStar(draw, trail[6].position, 6);
        M_DrawStar(draw, trail[4].position, 6);
        M_DrawStar(draw, trail[2].position, 6);
        M_DrawStar(draw, head->position, 7);
        if (draw->frame <= LAST_CIRCLE_FRAME && (draw->stage_frame & 7) == i) {
            const MATH16_VECTOR node = M_Node(draw, (size_t)i * NODES + 14);
            const MATH16_VECTOR center = { node.x, Math16_Wrap(node.y + 256) };
            EffectPool_AddCircle(center, true);
        }
    }
}

static void M_Reset(void)
{
    memset(m_Stars, 0, sizeof(m_Stars));
}

static bool M_Draw(const BOMB_DRAW *const draw)
{
    Draw_OpaqueSprite(&draw->assets->picture, 0, 80, 16);
    Draw_BoxFill(&m_Screen, 32, 16, 79, 383, 15);
    Draw_BoxFill(&m_Screen, 368, 16, 415, 383, 15);
    M_UpdateStars(draw);
    EffectPool_SetCircleColor(9);
    if (draw->frame <= 64) {
        Palette_SetToneQuiet(196 - (draw->frame - FIRST_FRAME) * 3);
        return true;
    }
    if (draw->frame <= LAST_CIRCLE_FRAME && (draw->stage_frame & 3) == 0) {
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    return false;
}

const BOMB_STRATEGY g_BombReimu = {
    .mask_path = "main/BB0.BB",
    .picture_path = "main/BB0.CDG",
    .invincibility = 192,
    .clear_time = 192,
    .mask_frames = 32,
    .stop_frame = 32,
    .fade_frame = 128,
    .end_frame = 160,
    .scroll_frame = 130,
    .fade_step = 3,
    .reset = M_Reset,
    .draw = M_Draw,
};
