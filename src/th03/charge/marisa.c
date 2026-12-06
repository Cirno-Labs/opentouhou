#include "th03/charge.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR history[12];
    bool active;
    uint8_t frame;
} MARISA_SHOT;

static MARISA_SHOT m_Shots[2];

static const uint8_t m_BandStarts[3] = { 11, 6, 3 };
static const uint8_t m_BandEnds[3] = { 6, 3, 0 };
// clang-format off
static const uint8_t m_BandColors[3][2] = {
    { 9, 2 },
    { 10, 9 },
    { 10, 15 },
};
// clang-format on

static void M_Init(void)
{
    memset(m_Shots, 0, sizeof(m_Shots));
}

static void M_BeginRound(void)
{
    for (uint8_t player = 0; player < 2; player++) {
        m_Shots[player].active = false;
    }
}

static void M_Beam(
    const CHARGE_DRAW *const draw, const MATH16_VECTOR center,
    const uint8_t even, const uint8_t odd)
{
    const int16_t x = Math16_Wrap(
        16 + draw->player * 320 + Math16_ToPixel(center.x) + draw->shift);
    const int16_t bottom = center.y / 32 - (center.y % 32 < 0) + 8;
    const CLIP clip = { 0, 0, 639, 199 };
    for (int16_t column = x - 2; column <= x + 1; column++) {
        const uint8_t color = ((uint16_t)column & 1) != 0 ? odd : even;
        Draw_BoxFill(&clip, column, 8, column, bottom, color);
    }
}

static CHARGE_RESULT M_Add(const uint8_t player, const MATH16_VECTOR center)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    MARISA_SHOT *const shot = &m_Shots[player];
    shot->active = true;
    shot->frame = 0;
    for (size_t i = 0; i < 12; i++) {
        shot->history[i] =
            (MATH16_VECTOR) { center.x, Math16_Wrap(center.y - 256) };
    }
    result.stop_shooting = true;
    result.sound = AUDIO_EFFECT_CHARGE_START;
    return result;
}

static CHARGE_RESULT M_AddHyper(
    const uint8_t player, const MATH16_VECTOR center)
{
    MARISA_SHOT *const shot = &m_Shots[player];
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    if (!shot->active) {
        result = Charge_Add(player, center);
    }
    shot->frame = 16;
    result.stop_shooting = true;
    return result;
}

static CHARGE_RESULT M_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    CHARGE_RESULT result = { .sound = AUDIO_EFFECT_NONE };
    MARISA_SHOT *const shot = &m_Shots[player];
    if (!shot->active) {
        return result;
    }
    result.clear_charge = true;
    shot->frame++;
    for (uint8_t i = 11; i > 0; i--) {
        shot->history[i] = shot->history[i - 1];
        shot->history[i].y = Math16_Wrap(shot->history[i].y + 24);
    }
    if (shot->frame < 24) {
        shot->history[0] =
            (MATH16_VECTOR) { center.x, Math16_Wrap(center.y - 256) };
    } else if (shot->frame > 36) {
        result.resume_shooting = true;
        shot->active = false;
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
    const MARISA_SHOT *const shot = &m_Shots[player];
    if (!shot->active) {
        return hit;
    }
    for (size_t i = 0; i < 12; i += 4) {
        const MATH16_VECTOR p = shot->history[i];
        if (p.x >= left.x && p.x <= right.x && p.y >= left.y) {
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
    const int16_t foreground_shift = draw.shift;
    const uint8_t player = draw.player;
    const MARISA_SHOT *const shot = &m_Shots[player];
    if (!shot->active) {
        return;
    }
    for (uint8_t band = 0; band < 3; band++) {
        int16_t previous_x = 0;
        for (uint8_t i = m_BandStarts[band]; i > m_BandEnds[band]; i--) {
            const MATH16_VECTOR center = shot->history[i];
            const int16_t x = Math16_Wrap(
                16 + player * 320 + Math16_ToPixel(center.x)
                + foreground_shift);
            if (previous_x != x) {
                M_Beam(
                    &draw, center, m_BandColors[band][0],
                    m_BandColors[band][1]);
            }
            previous_x = x;
        }
    }
    M_Beam(&draw, shot->history[0], 15, 15);
}

const CHARGE_STRATEGY g_ChargeMarisa = {
    .init = M_Init,
    .begin_round = M_BeginRound,
    .add = M_Add,
    .add_hyper = M_AddHyper,
    .update = M_Update,
    .hit = M_Hit,
    .draw = M_Draw,
};
