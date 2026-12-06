#include "th03/charge.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    uint8_t state;
    uint8_t frame;
} YUMEMI_SHOT;

static YUMEMI_SHOT m_Shots[2];

static void M_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
}

static void M_Ring(
    const CHARGE_DRAW *const draw, const SPRITE_VIEW sprite,
    const MATH16_VECTOR center, const int16_t radius, const uint8_t phase)
{
    for (uint8_t i = 0; i < 16; i++) {
        const uint8_t angle = (uint8_t)(draw->frame * 2 + i * 16);
        const MATH16_VECTOR position = {
            Math16_PolarX(Math16_Wrap(center.x - 256), radius, angle),
            Math16_PolarY(Math16_Wrap(center.y - 256), radius, angle + phase),
        };
        Charge_Put(draw, sprite, position, 0, 16, -1, DRAW_REPLACE);
    }
}

static CHARGE_RESULT M_Add(const uint8_t player, const MATH16_VECTOR center)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    YUMEMI_SHOT *const shot = &m_Shots[player];
    shot->state = 1;
    shot->frame = 0;
    shot->center = center;
    return result;
}

static CHARGE_RESULT M_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    YUMEMI_SHOT *const shot = &m_Shots[player];
    if (shot->state == 0) {
        return result;
    }
    const uint8_t frame = ++shot->frame;
    if (shot->state == 1) {
        shot->center.y = Math16_Wrap(shot->center.y - 64);
        if (frame >= 64 || shot->center.y <= 0) {
            shot->state = 2;
            shot->frame = 0;
            result.sound = AUDIO_EFFECT_BURST;
        }
    } else {
        if (frame >= 24 && frame % 2 == 0) {
            result.sound = AUDIO_EFFECT_CHARGE_FIRE;
        }
        if (frame >= 64) {
            shot->state = 0;
        }
    }
    result.clear_charge = true;
    return result;
}

static CHARGE_HIT M_Hit(const uint8_t player, const CHARGE_TARGET *const target)
{
    const MATH16_VECTOR radius = target->radius;
    const MATH16_VECTOR left = target->left;
    const MATH16_VECTOR right = target->right;
    const int16_t foreground_shift = target->foreground_shift;
    CHARGE_HIT hit = { .sound = AUDIO_EFFECT_NONE };
    YUMEMI_SHOT *const shot = &m_Shots[player];
    if (shot->state == 0) {
        return hit;
    }
    if (shot->state == 1) {
        if (Math16_Wrap(shot->center.x - 128) <= right.x
            && Math16_Wrap(shot->center.x + 128) >= left.x
            && Math16_Wrap(shot->center.y - 128) <= right.y
            && Math16_Wrap(shot->center.y + 128) >= left.y) {
            shot->state = 2;
            shot->frame = 0;
            hit.sound = AUDIO_EFFECT_BURST;
        }
    } else if (
        Math16_Wrap(shot->center.x - 896) <= right.x
        && Math16_Wrap(shot->center.x + 896) >= left.x
        && Math16_Wrap(shot->center.y - 896) <= right.y
        && Math16_Wrap(shot->center.y + 896) >= left.y) {
        Charge_Circle(player, left, radius, foreground_shift);
        hit.damage = 1;
    }
    return hit;
}

static void M_Draw(
    const CHARGE_DRAW draw, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra)
{
    const uint8_t player = draw.player;
    const YUMEMI_SHOT *const shot = &m_Shots[player];
    if (shot->state == 0) {
        return;
    }
    const uint8_t frame = shot->frame;
    const uint16_t x = (frame & 1) * 32;
    if (shot->state == 1) {
        Charge_Put(
            &draw, Charge_View(extra, x, 64, 32, 16), shot->center, -16, 0, -1,
            DRAW_REPLACE);
        return;
    }
    CHARGE_DRAW ring_draw = draw;
    ring_draw.frame = frame;
    const SPRITE_VIEW sprite = Charge_View(extra, x, 96, 32, 16);
    if (frame < 8) {
        M_Ring(&ring_draw, sprite, shot->center, frame * 128, 0);
    } else if (frame < 16) {
        M_Ring(&ring_draw, sprite, shot->center, (frame - 7) * 128, 32);
    } else if (frame < 24) {
        M_Ring(&ring_draw, sprite, shot->center, (frame - 15) * 128, 224);
    } else if (frame < 32) {
        M_Ring(&ring_draw, sprite, shot->center, (frame - 24) * 128, 0);
    } else if (frame < 40) {
        M_Ring(&ring_draw, sprite, shot->center, (frame - 31) * 128, 32);
    } else if (frame < 48) {
        M_Ring(&ring_draw, sprite, shot->center, (frame - 39) * 128, 224);
    } else if (frame < 64) {
        if (frame < 56) {
            M_Ring(&ring_draw, sprite, shot->center, (frame - 47) * 128, 32);
            M_Ring(&ring_draw, sprite, shot->center, (frame - 47) * 128, 224);
        }
        M_Ring(&ring_draw, sprite, shot->center, (frame - 48) * 128, 0);
    }
}

const CHARGE_STRATEGY g_ChargeYumemi = {
    .init = M_Init,
    .add = M_Add,
    .update = M_Update,
    .hit = M_Hit,
    .draw = M_Draw,
};
