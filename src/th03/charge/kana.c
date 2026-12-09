#include "th03/charge.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR history[13];
    uint8_t angle;
    uint8_t length;
} KANA_SHOT;

static KANA_SHOT m_Shots[2][4];
static uint8_t m_Active[2];
static uint8_t m_Frame[2];

static const uint8_t m_ShotAngles[4] = { 0x90, 0xb8, 0xc8, 0xf0 };

static void M_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
    memset(m_Active, 0, sizeof(m_Active));
    memset(m_Frame, 0, sizeof(m_Frame));
}

static CHARGE_RESULT M_Add(const uint8_t player, const MATH16_VECTOR center)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    m_Active[player] = 1;
    m_Frame[player] = 0;
    for (size_t i = 0; i < 4; i++) {
        KANA_SHOT *const shot = &m_Shots[player][i];
        for (size_t j = 0; j < 13; j++) {
            shot->history[j] = center;
        }
        shot->length = 48;
        shot->angle = m_ShotAngles[i];
    }
    return result;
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
    for (size_t i = 0; i < 4; i++) {
        KANA_SHOT *const shot = &m_Shots[player][i];
        const MATH16_VECTOR velocity =
            Math16_ToVector(shot->length, shot->angle);
        for (uint8_t j = 12; j > 0; j--) {
            shot->history[j] = shot->history[j - 1];
        }
        Charge_Advance(&shot->history[0], velocity);
        if (state == 1) {
            shot->length--;
        }
    }
    if (state == 1) {
        m_Shots[player][3].angle -= 2;
        m_Shots[player][0].angle += 2;
        if (m_Frame[player] > 40) {
            m_Active[player] = 2;
            for (size_t i = 0; i < 4; i++) {
                m_Shots[player][i].length = 128;
            }
        }
    }
    if (m_Shots[player][0].history[12].y <= -256) {
        m_Active[player] = 0;
    }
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
        for (size_t j = 0; j <= 12; j += 4) {
            if (Charge_Overlap(
                    m_Shots[player][i].history[j], left, right, 192)) {
                Charge_Circle(player, left, radius, foreground_shift);
                hit.damage = 1;
                return hit;
            }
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
        const KANA_SHOT *const shot = &m_Shots[player][i];
        for (int16_t sample = 12; sample >= 0; sample -= 4) {
            Charge_Put(
                &draw, Charge_View(extra, 0, sample * 8, 32, 16),
                shot->history[sample], -16, 0, -1, DRAW_OR);
        }
    }
}

const CHARGE_STRATEGY g_ChargeKana = {
    .init = M_Init,
    .add = M_Add,
    .update = M_Update,
    .hit = M_Hit,
    .draw = M_Draw,
};
