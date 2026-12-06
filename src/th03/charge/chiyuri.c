#include "th03/charge.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    uint8_t age;
    uint8_t animation;
} CHIYURI_SHOT;

static CHIYURI_SHOT m_Shots[2][8];

static void M_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
}

static CHARGE_RESULT M_Add(const uint8_t player, const MATH16_VECTOR center)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    m_Shots[player][0].animation = 0;
    m_Shots[player][0].center = center;
    result.stop_shooting = true;
    for (uint8_t i = 0; i < 8; i++) {
        m_Shots[player][i].age = i * 4 + 2;
    }
    return result;
}

static CHARGE_RESULT M_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    if (m_Shots[player][7].age == 0) {
        return result;
    }
    result.clear_charge = true;
    for (int16_t i = 7; i >= 0; i--) {
        CHIYURI_SHOT *const shot = &m_Shots[player][i];
        if (shot->age == 0) {
            return result;
        }
        if (shot->age != 1) {
            if (--shot->age == 1) {
                shot->center = center;
                result.sound = AUDIO_EFFECT_CHARGE_FIRE;
            }
        } else {
            shot->center.y = Math16_Wrap(shot->center.y - 224);
            if (shot->center.y < -768) {
                if (i == 7) {
                    result.resume_shooting = true;
                }
                shot->age = 0;
                continue;
            }
        }
        shot->animation++;
    }
    return result;
}

static CHARGE_HIT M_Hit(const uint8_t player, const CHARGE_TARGET *const target)
{
    const MATH16_VECTOR radius = target->radius;
    const MATH16_VECTOR left = target->left;
    const MATH16_VECTOR right = target->right;
    const int16_t foreground_shift = target->foreground_shift;
    CHARGE_HIT hit = { .sound = AUDIO_EFFECT_NONE };
    for (int16_t i = 7; i >= 0; i--) {
        const CHIYURI_SHOT *const shot = &m_Shots[player][i];
        if (shot->age == 0) {
            break;
        }
        const MATH16_VECTOR p = shot->center;
        if (shot->age == 1 && Math16_Wrap(p.x - right.x) <= 224
            && Math16_Wrap(left.x - p.x) <= 224
            && Math16_Wrap(p.y - right.y) <= 512
            && Math16_Wrap(left.y - p.y) <= -256) {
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
    for (int16_t i = 7; i >= 0; i--) {
        const CHIYURI_SHOT *const shot = &m_Shots[player][i];
        if (shot->age == 0) {
            break;
        }
        if (shot->age == 1) {
            Charge_Put(
                &draw,
                Charge_View(extra, (shot->animation & 1) * 32, 0, 32, 24),
                shot->center, -16, -8, -1, DRAW_REPLACE);
        }
    }
}

const CHARGE_STRATEGY g_ChargeChiyuri = {
    .init = M_Init,
    .add = M_Add,
    .update = M_Update,
    .hit = M_Hit,
    .draw = M_Draw,
};
