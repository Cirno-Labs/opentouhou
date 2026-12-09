#include "th03/charge.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    uint8_t angle;
} RIKAKO_SHOT;

static RIKAKO_SHOT m_Shots[2][4];
static MATH16_VECTOR m_Center[2];
static int16_t m_Radius[2];
static uint8_t m_Active[2];
static uint8_t m_Frame[2];

static void M_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
    memset(m_Center, 0, sizeof(m_Center));
    memset(m_Radius, 0, sizeof(m_Radius));
    memset(m_Active, 0, sizeof(m_Active));
    memset(m_Frame, 0, sizeof(m_Frame));
}

static CHARGE_RESULT M_Add(const uint8_t player, const MATH16_VECTOR center)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    m_Active[player] = 1;
    m_Frame[player] = 0;
    m_Radius[player] = 128;
    m_Center[player] = center;
    for (uint8_t i = 0; i < 4; i++) {
        m_Shots[player][i].center = center;
        m_Shots[player][i].angle = i * 64 + 32;
    }
    return result;
}

static CHARGE_RESULT M_AddHyper(
    const uint8_t player, const MATH16_VECTOR center)
{
    Charge_Add(player, center);
    m_Active[player] = 2;
    return (CHARGE_RESULT) { .sound = AUDIO_EFFECT_NONE };
}

static CHARGE_RESULT M_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    const uint8_t state = m_Active[player];
    if (state == 0) {
        return result;
    }
    result.clear_charge = true;
    const uint8_t frame = m_Frame[player];
    MATH16_VECTOR *const field = &m_Center[player];
    if (state == 1) {
        field->y = Math16_Wrap(field->y - 32);
    } else {
        *field = center;
    }
    int16_t radius = m_Radius[player];
    for (uint8_t i = 0; i < 4; i++) {
        RIKAKO_SHOT *const shot = &m_Shots[player][i];
        shot->center = *field;
        Charge_Advance(&shot->center, Math16_ToVector(radius, shot->angle));
        shot->angle += (i & 1) != 0 ? 8 : -8;
    }
    if (frame < 32) {
        radius = Math16_Wrap(radius + 32);
    } else if (state == 1) {
        if (frame > 128) {
            radius = Math16_Wrap(radius + 96);
            if (frame > 144) {
                m_Active[player] = 0;
            }
        }
    } else {
        m_Frame[player] = 32;
    }
    m_Radius[player] = radius;
    m_Frame[player]++;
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
    for (size_t i = 0; i < 4; i++) {
        if (Charge_Overlap(m_Shots[player][i].center, left, right, 192)) {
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
    for (size_t i = 0; i < 4; i++) {
        Charge_Put(
            &draw, Charge_View(extra, 0, 0, 32, 16), m_Shots[player][i].center,
            -16, 0, -1, DRAW_REPLACE);
    }
}

static void M_EndHyper(const uint8_t player)
{
    m_Active[player] = 0;
}

const CHARGE_STRATEGY g_ChargeRikako = {
    .init = M_Init,
    .add = M_Add,
    .add_hyper = M_AddHyper,
    .end_hyper = M_EndHyper,
    .update = M_Update,
    .hit = M_Hit,
    .draw = M_Draw,
};
