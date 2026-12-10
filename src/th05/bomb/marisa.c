#include "th05/audio.h"
#include "th05/bomb.h"
#include "th05/display/draw.h"
#include "th05/shot_pool.h"
#include "th05/spark_pool.h"

#include "pc98/zun/palette.h"

#include <string.h>

// Marisa: from frame 16, a laser rises from the player every fourth frame
// and narrows for 20 frames, in eight slots. Her shots stop meanwhile.

#define LASERS 8
#define FIRST_FRAME 16

// The X of a free slot.
#define NONE (-999)

typedef struct {
    MATH16_VECTOR center;
    int16_t radius;
} LASER;

static LASER m_Lasers[LASERS];

static const CLIP m_Screen = { 0, 0, 639, 399 };
static const CLIP m_Playfield = { 32, 16, 415, 383 };

// Fires a laser into the frame's slot on every fourth frame, shown at
// once at tone 170, else shows tone 100. Then draws every laser as three
// nested columns up from its center and a disc, and narrows it.
static void M_UpdateLasers(const BOMB_DRAW *const draw)
{
    if (draw->frame == FIRST_FRAME) {
        for (size_t i = 0; i < LASERS; i++) {
            m_Lasers[i].center.x = NONE;
        }
    }
    if (draw->frame % 4 == 0) {
        LASER *const laser = &m_Lasers[(draw->frame - FIRST_FRAME) / 4 & 7];
        SparkPool_AddCircle(draw->player, 192, 24);
        laser->center = draw->player;
        laser->radius = 24;
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
        Palette_SetTone(170);
    } else {
        Palette_SetTone(100);
    }
    for (size_t i = 0; i < LASERS; i++) {
        LASER *const laser = &m_Lasers[i];
        if (laser->center.x == NONE) {
            continue;
        }
        const int16_t x = (int16_t)(laser->center.x / 16 + 32);
        const int16_t y = (int16_t)(laser->center.y / 16 + 16);
        int16_t half = (int16_t)(laser->radius / 2);
        Draw_BoxFill(&m_Playfield, x - half, 16, x + half, y, 8);
        half--;
        Draw_BoxFill(&m_Playfield, x - half, 16, x + half, y, 9);
        half--;
        Draw_BoxFill(&m_Playfield, x - half, 16, x + half, y, 15);
        Draw_CircleFill((MATH16_VECTOR) { x, y }, (uint16_t)laser->radius, 15);
        laser->radius--;
        if (laser->radius < 4) {
            laser->center.x = NONE;
        }
    }
}

static void M_Reset(void)
{
    memset(m_Lasers, 0, sizeof(m_Lasers));
}

static bool M_Draw(const BOMB_DRAW *const draw)
{
    Draw_OpaqueSprite(&draw->assets->picture, 0, 112, 16);
    Draw_BoxFill(&m_Screen, 32, 16, 111, 383, 1);
    Draw_BoxFill(&m_Screen, 336, 16, 415, 383, 1);
    if (draw->frame < FIRST_FRAME) {
        Palette_SetToneQuiet(196 - draw->frame * 6);
        return true;
    }
    M_UpdateLasers(draw);
    ShotPool_BlockFiring();
    return draw->frame == FIRST_FRAME;
}

const BOMB_STRATEGY g_BombMarisa = {
    .mask_path = "main/BB1.BB",
    .picture_path = "main/BB1.CDG",
    .invincibility = 160,
    .clear_time = 128,
    .mask_frames = 0,
    .stop_frame = 2,
    .fade_frame = 80,
    .end_frame = 96,
    .scroll_frame = 82,
    .fade_step = 6,
    .reset = M_Reset,
    .draw = M_Draw,
};
