#include "th03/charge.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR history[7];
    uint8_t state;
    uint8_t frame;
    uint8_t angle;
    uint8_t speed;
} REIMU_SHOT;

static REIMU_SHOT m_Shots[2][12];
static bool m_Alternate;

static const int16_t m_BeamColors[4] = { 2, 5, 6, -1 };

static void M_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
    m_Alternate = false;
}

static void M_BeginRound(void)
{
    for (uint8_t player = 0; player < 2; player++) {
        for (size_t i = 0; i < 12; i++) {
            m_Shots[player][i].state = 0;
        }
    }
}

static CHARGE_RESULT M_Add(const uint8_t player, const MATH16_VECTOR center)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    for (uint8_t i = 0; i < 4; i++) {
        REIMU_SHOT *const shot = &m_Shots[player][i];
        shot->state = 1;
        shot->frame = 0;
        for (size_t j = 0; j < 7; j++) {
            shot->history[j] = center;
        }
        shot->angle = 0x90 + i * 0x20;
        shot->speed = 0x60;
    }
    m_Alternate = true;
    return result;
}

static CHARGE_RESULT M_AddHyper(
    const uint8_t player, const MATH16_VECTOR center)
{
    for (size_t i = 0; i < 12; i++) {
        REIMU_SHOT *const shot = &m_Shots[player][i];
        if (shot->state != 0) {
            continue;
        }
        shot->state = 2;
        shot->frame = 0;
        for (size_t j = 0; j < 7; j++) {
            shot->history[j] = center;
        }
        shot->angle = 0xc0;
        shot->speed = 0xc0;
        break;
    }
    m_Alternate = false;
    return (CHARGE_RESULT) { .sound = AUDIO_EFFECT_NONE };
}

static CHARGE_RESULT M_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    for (uint8_t i = 0; i < 12; i++) {
        REIMU_SHOT *const shot = &m_Shots[player][i];
        if (shot->state == 0) {
            continue;
        }
        result.clear_charge = true;
        for (uint8_t j = 6; j > 0; j--) {
            shot->history[j] = shot->history[j - 1];
        }
        Charge_Advance(
            &shot->history[0], Math16_ToVector(shot->speed, shot->angle));
        if (shot->state == 1) {
            if (shot->speed != 0) {
                shot->speed -= 4;
            } else if (shot->frame >= 64) {
                shot->state = 2;
                shot->angle = i < 2 ? 0xb0 : 0xd0;
                shot->speed = 0xe0;
            }
        }
        shot->frame++;
        if (Charge_Outside(shot->history[6], 384)) {
            shot->state = 0;
        }
    }
    return result;
}

static CHARGE_HIT M_Hit(const uint8_t player, const CHARGE_TARGET *const target)
{
    const MATH16_VECTOR radius = target->radius;
    const MATH16_VECTOR left = target->left;
    const MATH16_VECTOR right = target->right;
    const uint16_t result_frame = target->result_frame;
    const int16_t foreground_shift = target->foreground_shift;
    CHARGE_HIT hit = { .sound = AUDIO_EFFECT_NONE };
    if (m_Alternate && (result_frame & 1) != 0) {
        return hit;
    }
    for (size_t i = 0; i < 6; i++) {
        const REIMU_SHOT *const shot = &m_Shots[player][i];
        const MATH16_VECTOR p = shot->history[0];
        if (shot->state != 0 && p.x > -256 && p.x < 4608 && p.y > -256
            && Charge_Overlap(p, left, right, 320)) {
            Charge_Circle(player, left, radius, foreground_shift);
            hit.damage = 1;
            return hit;
        }
    }
    return hit;
}

static void M_Draw(
    const CHARGE_DRAW draw, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra)
{
    const uint16_t result_frame = draw.frame;
    const uint8_t player = draw.player;
    for (size_t i = 0; i < 12; i++) {
        const REIMU_SHOT *const shot = &m_Shots[player][i];
        if (shot->state == 0) {
            continue;
        }
        for (uint8_t pass = 0; pass < 4; pass++) {
            const uint8_t cel = (3 - pass + result_frame) & 3;
            Charge_Put(
                &draw, Charge_View(extra, cel * 48, 96, 48, 24),
                shot->history[6 - pass * 2], -24, -8, m_BeamColors[pass],
                DRAW_REPLACE);
        }
    }
}

const CHARGE_STRATEGY g_ChargeReimu = {
    .init = M_Init,
    .begin_round = M_BeginRound,
    .add = M_Add,
    .add_hyper = M_AddHyper,
    .update = M_Update,
    .hit = M_Hit,
    .draw = M_Draw,
};
