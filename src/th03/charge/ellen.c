#include "th03/charge.h"
#include "th03/enemy_pool.h"

#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    uint8_t state;
    uint8_t phase;
    uint8_t angle;
    uint8_t length;
} ELLEN_SHOT;

static ELLEN_SHOT m_Shots[2][32];

static void M_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
}

static void M_BeginRound(void)
{
    for (uint8_t player = 0; player < 2; player++) {
        for (size_t i = 0; i < 32; i++) {
            m_Shots[player][i].state = 0;
        }
    }
}

static CHARGE_RESULT M_Add(const uint8_t player, const MATH16_VECTOR center)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    for (uint8_t i = 0; i < 32; i++) {
        ELLEN_SHOT *const shot = &m_Shots[player][i];
        shot->state = i * 2;
        shot->phase = 0;
        shot->center = center;
        shot->angle = (uint8_t)Random_RingU16();
        shot->length = 80;
    }
    return result;
}

static CHARGE_RESULT M_AddHyper(
    const uint8_t player, const MATH16_VECTOR center)
{
    for (size_t i = 0; i < 32; i++) {
        ELLEN_SHOT *const shot = &m_Shots[player][i];
        if (shot->state != 0) {
            continue;
        }
        shot->state = 1;
        shot->phase = 0;
        shot->center = center;
        shot->angle = (uint8_t)Random_RingU16();
        shot->length = 80;
        break;
    }
    return (CHARGE_RESULT) { .sound = AUDIO_EFFECT_NONE };
}

static CHARGE_RESULT M_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    bool active = false;
    for (size_t i = 0; i < 32; i++) {
        active |= m_Shots[player][i].state != 0;
    }
    if (!active) {
        return result;
    }
    MATH16_VECTOR target = EnemyPool_SelectTarget(player, boss);
    target.y = Math16_Wrap(target.y - 1760);
    result.clear_charge = true;
    for (size_t i = 0; i < 32; i++) {
        ELLEN_SHOT *const shot = &m_Shots[player][i];
        if (shot->state == 0) {
            continue;
        }
        if (shot->state == 1) {
            Charge_Advance(&shot->center, shot->velocity);
            if (shot->phase == 0) {
                shot->length -= 2;
                shot->velocity = Math16_ToVector(shot->length, shot->angle);
                if (shot->length == 0) {
                    shot->phase = 1;
                    shot->angle = Math16_AngleAbs32(
                        Math16_Wrap(target.y - shot->center.y),
                        Math16_Wrap(target.x - shot->center.x));
                    shot->velocity = Math16_ToVector(160, shot->angle);
                }
            } else if (Charge_Outside(shot->center, 128)) {
                shot->state = 0;
            }
        } else {
            if (--shot->state == 1) {
                result.sound = AUDIO_EFFECT_SHOT;
            }
            shot->center = center;
        }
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
    for (size_t i = 0; i < 32; i++) {
        ELLEN_SHOT *const shot = &m_Shots[player][i];
        const MATH16_VECTOR p = shot->center;
        if (shot->state == 1 && p.x >= left.x && p.x <= right.x && p.y >= left.y
            && p.y <= right.y) {
            Charge_Circle(player, left, radius, foreground_shift);
            shot->state = 0;
            hit.damage += 2;
        }
    }
    return hit;
}

static void M_Draw(
    const CHARGE_DRAW draw, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra)
{
    const uint8_t player = draw.player;
    for (size_t i = 0; i < 32; i++) {
        const ELLEN_SHOT *const shot = &m_Shots[player][i];
        if (shot->state == 1) {
            const uint8_t cel = (uint8_t)(shot->angle + 16) >> 5;
            Charge_Put(
                &draw, Charge_View(normal, 128 + cel * 16, 0, 16, 8),
                shot->center, -8, 8, -1, DRAW_REPLACE);
        }
    }
}

const CHARGE_STRATEGY g_ChargeEllen = {
    .init = M_Init,
    .begin_round = M_BeginRound,
    .add = M_Add,
    .add_hyper = M_AddHyper,
    .update = M_Update,
    .hit = M_Hit,
    .draw = M_Draw,
};
