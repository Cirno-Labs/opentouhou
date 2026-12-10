#include "th05/bomb.h"
#include "th05/display/draw.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

// Mima: her portrait sits in a blue frame cut by a white gap, while a
// ring around it shrinks and discs fly in to its center, a new one every
// fourth frame in eight slots. Disc positions are screen pixels.

#define CIRCLES 8

// The center that the ring and the discs close in on.
#define CENTER_X 224
#define CENTER_Y 117

// The X of a free slot.
#define NONE (-999)

typedef struct {
    MATH16_VECTOR center;
    int16_t distance;
    uint8_t angle;
} CIRCLE;

static CIRCLE m_Circles[CIRCLES];

static const CLIP m_Screen = { 0, 0, 639, 399 };
static const CLIP m_Playfield = { 32, 16, 415, 383 };

// Frees every slot on frame 1, after frame 0 seeded slot 4. Every fourth
// frame seeds its slot at distance 256; each disc then moves to its
// distance from the center at its angle, is drawn at half that radius
// and closes in by 16.
static void M_UpdateCircles(const BOMB_DRAW *const draw)
{
    if (draw->frame == 1) {
        for (size_t i = 0; i < CIRCLES; i++) {
            m_Circles[i].center.x = NONE;
        }
    }
    if (draw->frame % 4 == 0) {
        CIRCLE *const circle = &m_Circles[(draw->frame - 16) / 4 & 7];
        circle->center = draw->player;
        circle->distance = 256;
        circle->angle = (uint8_t)Random_RingU16();
    }
    for (size_t i = 0; i < CIRCLES; i++) {
        CIRCLE *const circle = &m_Circles[i];
        if (circle->center.x == NONE) {
            continue;
        }
        circle->center = (MATH16_VECTOR) {
            Math16_PolarX(CENTER_X, circle->distance, circle->angle),
            Math16_PolarY(CENTER_Y, circle->distance, circle->angle),
        };
        const uint16_t radius = (uint16_t)(circle->distance / 2);
        Draw_CircleFill(circle->center, radius, 15);
        circle->distance = (int16_t)(circle->distance - 16);
        if (circle->distance < 4) {
            circle->center.x = NONE;
        }
    }
}

// Fills the frame in color 1: two bands above and below the portrait and
// a column on each side, with a white gap through the bands.
static void M_DrawBackdrop(void)
{
    Draw_Band(336, 1);
    Draw_Band(16, 1);
    Draw_BoxFill(&m_Screen, 32, 64, 63, 335, 1);
    Draw_BoxFill(&m_Screen, 384, 64, 415, 335, 1);
    Draw_BoxFill(&m_Screen, 208, 336, 239, 383, 15);
    Draw_BoxFill(&m_Screen, 208, 16, 239, 63, 15);
}

// Lines the gap in the bands with two colors.
static void M_DrawGapEdges(void)
{
    static const int16_t columns[4] = { 209, 238, 208, 239 };
    for (size_t i = 0; i < 4; i++) {
        const int16_t x = columns[i];
        const uint8_t color = i < 2 ? 7 : 6;
        Draw_BoxFill(&m_Playfield, x, 16, x, 63, color);
        Draw_BoxFill(&m_Playfield, x, 336, x, 383, color);
    }
}

static void M_Reset(void)
{
    memset(m_Circles, 0, sizeof(m_Circles));
}

static bool M_Draw(const BOMB_DRAW *const draw)
{
    Draw_OpaqueSprite(&draw->assets->picture, 0, 64, 64);
    M_DrawBackdrop();
    M_DrawGapEdges();
    M_UpdateCircles(draw);
    const int16_t radius = 224 - draw->frame;
    if (radius > 0) {
        const MATH16_VECTOR center = { CENTER_X, CENTER_Y };
        Draw_Circle(&m_Playfield, center, (uint16_t)radius, 15);
    }
    Palette_SetToneQuiet(100 + draw->frame);
    return true;
}

const BOMB_STRATEGY g_BombMima = {
    .mask_path = "main/BB2.BB",
    .picture_path = "main/BB2.CDG",
    .invincibility = 144,
    .clear_time = 96,
    .mask_frames = 0,
    .stop_frame = 2,
    .fade_frame = 64,
    .end_frame = 80,
    .scroll_frame = 66,
    .fade_step = 6,
    .reset = M_Reset,
    .draw = M_Draw,
};
