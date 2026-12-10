#include "th05/audio.h"
#include "th05/bomb.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"

#include "pc98/zun/palette.h"

#include <string.h>

// Yuuka: sixteen copies of her shape spin out from a point as a growing
// ring, while the screen flashes every fourth frame. The ring's positions
// are screen pixels.

#define FIRST_FRAME 32

static struct {
    int16_t distance;
    uint8_t angle;
} m_Heart;

static const CLIP m_Screen = { 0, 0, 639, 399 };

// Starts the ring at distance 16 on the first frame, retaining the angle
// of the bomb before. Draws the shapes that start inside the screen
// area 0..384 by 0..336, then turns the ring by 2 and widens it by 2.
static void M_UpdateHeart(const BOMB_DRAW *const draw)
{
    if (draw->frame == FIRST_FRAME) {
        m_Heart.distance = 16;
    }
    const BOMB_ASSETS *const assets = draw->assets;
    for (size_t i = 0; i < 16; i++) {
        const int16_t x = Math16_PolarX(192, m_Heart.distance, m_Heart.angle);
        const int16_t y = Math16_PolarY(160, m_Heart.distance, m_Heart.angle);
        if (x >= 0 && x <= 384 && y >= 0 && y <= 336) {
            Draw_PackedPatternMask(
                assets->patterns, BOMB_SHAPE_PATTERN - assets->first, x, y, 0,
                15, true);
        }
        m_Heart.angle = (uint8_t)(m_Heart.angle + 0x10);
    }
    m_Heart.angle = (uint8_t)(m_Heart.angle + 2);
    m_Heart.distance = (int16_t)(m_Heart.distance + 2);
}

static void M_Reset(void)
{
    memset(&m_Heart, 0, sizeof(m_Heart));
}

static bool M_Draw(const BOMB_DRAW *const draw)
{
    Draw_OpaqueSprite(&draw->assets->picture, 0, 96, 16);
    Draw_BoxFill(&m_Screen, 32, 16, 95, 383, 14);
    Draw_BoxFill(&m_Screen, 352, 16, 415, 383, 14);
    M_UpdateHeart(draw);
    EffectPool_SetCircleColor(9);
    if (draw->frame <= 64) {
        Palette_SetToneQuiet(196 - (draw->frame - FIRST_FRAME) * 3);
        return true;
    }
    if (draw->frame % 4 == 0) {
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        Palette_SetTone(150);
    } else if (draw->frame % 4 == 2) {
        Palette_SetTone(100);
    }
    return false;
}

const BOMB_STRATEGY g_BombYuuka = {
    .mask_path = "main/BB3.BB",
    .picture_path = "main/BB3.CDG",
    .invincibility = 224,
    .clear_time = 192,
    .mask_frames = 32,
    .stop_frame = 32,
    .fade_frame = 160,
    .end_frame = 192,
    .scroll_frame = 161,
    .fade_step = 3,
    .reset = M_Reset,
    .draw = M_Draw,
};
