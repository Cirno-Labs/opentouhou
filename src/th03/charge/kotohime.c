#include "th03/charge.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    int16_t velocity_y;
    bool active;
} KOTOHIME_SHOT;

static KOTOHIME_SHOT m_Shots[2];

static void M_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
}

static CHARGE_RESULT M_Add(const uint8_t player, const MATH16_VECTOR center)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    KOTOHIME_SHOT *const shot = &m_Shots[player];
    shot->active = true;
    shot->center = center;
    shot->velocity_y = -16;
    result.sound = AUDIO_EFFECT_CHARGE_START;
    return result;
}

static CHARGE_RESULT M_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    KOTOHIME_SHOT *const shot = &m_Shots[player];
    if (!shot->active) {
        return result;
    }
    result.clear_charge = true;
    shot->center.y = Math16_Wrap(shot->center.y + shot->velocity_y);
    if (shot->center.y <= -256) {
        shot->active = false;
        return result;
    }
    shot->velocity_y = Math16_Wrap(shot->velocity_y - 2);
    return result;
}

static CHARGE_HIT M_Hit(const uint8_t player, const CHARGE_TARGET *const target)
{
    const MATH16_VECTOR radius = target->radius;
    const MATH16_VECTOR left = target->left;
    const MATH16_VECTOR right = target->right;
    const int16_t foreground_shift = target->foreground_shift;
    CHARGE_HIT hit = { .sound = AUDIO_EFFECT_NONE };
    const KOTOHIME_SHOT *const shot = &m_Shots[player];
    const MATH16_VECTOR p = shot->center;
    if (shot->active && Math16_Wrap(p.x - right.x) <= 640
        && Math16_Wrap(left.x - p.x) <= 640 && p.y >= left.y
        && p.y <= right.y) {
        Charge_Circle(player, left, radius, foreground_shift);
        hit.damage = 3;
        hit.one_hit = true;
    }
    return hit;
}

static void M_Draw(
    const CHARGE_DRAW draw, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra)
{
    const uint8_t player = draw.player;
    const KOTOHIME_SHOT *const shot = &m_Shots[player];
    if (shot->active) {
        Charge_Put(
            &draw, Charge_View(extra, 64, 96, 96, 16), shot->center, -48, 8, -1,
            DRAW_REPLACE);
    }
}

const CHARGE_STRATEGY g_ChargeKotohime = {
    .init = M_Init,
    .add = M_Add,
    .update = M_Update,
    .hit = M_Hit,
    .draw = M_Draw,
};
