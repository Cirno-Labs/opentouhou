#include "th03/charge.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    bool active;
} MIMA_SHOT;

static MIMA_SHOT m_Shots[2][15];
static uint8_t m_Active[2];
static uint8_t m_Frame[2];

static const uint8_t m_ShotAngles[6] = { 192, 182, 202, 192, 176, 208 };

static void M_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
    memset(m_Active, 0, sizeof(m_Active));
    memset(m_Frame, 0, sizeof(m_Frame));
}

static void M_BeginRound(void)
{
    for (uint8_t player = 0; player < 2; player++) {
        for (size_t i = 0; i < 15; i++) {
            m_Shots[player][i].active = false;
        }
    }
}

static CHARGE_RESULT M_Add(const uint8_t player, const MATH16_VECTOR center)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    m_Active[player] = 1;
    m_Frame[player] = 0;
    for (size_t i = 0; i < 15; i++) {
        MIMA_SHOT *const shot = &m_Shots[player][i];
        shot->active = i == 0;
        shot->center = center;
        shot->velocity = Math16_ToVector(176, m_ShotAngles[i % 6]);
    }
    return result;
}

static CHARGE_RESULT M_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    if (m_Active[player] == 0) {
        return result;
    }
    const uint8_t frame = ++m_Frame[player];
    for (uint8_t i = 0; i < 15; i++) {
        MIMA_SHOT *const shot = &m_Shots[player][i];
        if (!shot->active) {
            continue;
        }
        Charge_Advance(&shot->center, shot->velocity);
        if (Charge_Outside(shot->center, 256)) {
            shot->active = false;
            if (i == 14) {
                m_Active[player] = 0;
            }
        }
    }
    if (frame < 60 && frame % 4 == 0) {
        MIMA_SHOT *const shot = &m_Shots[player][frame / 4];
        shot->active = true;
        shot->center = center;
        result.sound = AUDIO_EFFECT_MIMA_CHARGE;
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
    if (m_Active[player] == 0) {
        return hit;
    }
    for (size_t i = 0; i < 15; i++) {
        const MIMA_SHOT *const shot = &m_Shots[player][i];
        const MATH16_VECTOR p = shot->center;
        if (shot->active && Math16_Wrap(p.x - 256) <= right.x
            && Math16_Wrap(p.x + 256) >= left.x && p.y >= left.y
            && p.y <= right.y) {
            Charge_Circle(player, left, radius, foreground_shift);
            hit.damage++;
        }
    }
    return hit;
}

static void M_Draw(
    const CHARGE_DRAW draw, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra)
{
    const uint8_t player = draw.player;
    if (m_Active[player] == 0) {
        return;
    }
    for (size_t i = 0; i < 15; i++) {
        const MIMA_SHOT *const shot = &m_Shots[player][i];
        if (shot->active) {
            Charge_Put(
                &draw, Charge_View(normal, 128 + (i % 3) * 32, 0, 32, 8),
                shot->center, -16, 8, -1, DRAW_REPLACE);
        }
    }
}

const CHARGE_STRATEGY g_ChargeMima = {
    .init = M_Init,
    .begin_round = M_BeginRound,
    .add = M_Add,
    .update = M_Update,
    .hit = M_Hit,
    .draw = M_Draw,
};
