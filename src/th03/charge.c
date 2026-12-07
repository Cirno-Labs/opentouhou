#include "th03/charge.h"

#include "th03/effect_pool.h"
#include "th03/session.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

static uint8_t m_Characters[2];

// Each character's charge shot, indexed by character.
static const CHARGE_STRATEGY *const m_Strategies[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = &g_ChargeReimu,
    [CHARACTER_MIMA] = &g_ChargeMima,
    [CHARACTER_MARISA] = &g_ChargeMarisa,
    [CHARACTER_ELLEN] = &g_ChargeEllen,
    [CHARACTER_KOTOHIME] = &g_ChargeKotohime,
    [CHARACTER_KANA] = &g_ChargeKana,
    [CHARACTER_RIKAKO] = &g_ChargeRikako,
    [CHARACTER_CHIYURI] = &g_ChargeChiyuri,
    [CHARACTER_YUMEMI] = &g_ChargeYumemi,
};

void Charge_Advance(MATH16_VECTOR *const center, const MATH16_VECTOR velocity)
{
    center->x = Math16_Wrap(center->x + velocity.x);
    center->y = Math16_Wrap(center->y + velocity.y);
}

bool Charge_Outside(const MATH16_VECTOR center, const int16_t radius)
{
    return center.x <= -radius || center.x >= 4608 + radius
        || center.y <= -radius || center.y >= 5888 + radius;
}

bool Charge_Overlap(
    const MATH16_VECTOR center, const MATH16_VECTOR left,
    const MATH16_VECTOR right, const int16_t margin)
{
    return Math16_Wrap(center.x - right.x) <= margin
        && Math16_Wrap(left.x - center.x) <= margin
        && Math16_Wrap(center.y - right.y) <= margin
        && Math16_Wrap(left.y - center.y) <= margin;
}

void Charge_Circle(
    const uint8_t player, const MATH16_VECTOR left, const MATH16_VECTOR radius,
    const int16_t shift)
{
    const uint16_t width = (uint16_t)(radius.x * 2);
    const uint16_t height = (uint16_t)(radius.y * 2);
    ASSERT(width != 0 && height != 0);
    const int16_t x = Math16_Wrap(left.x + Random_RingU16() % width);
    const int16_t y = Math16_Wrap(left.y + Random_RingU16() % height);
    EffectPool_AddHit(player, (MATH16_VECTOR) { x, y }, shift);
}

SPRITE_VIEW Charge_View(
    const PI_IMAGE *const picture, const uint16_t x, const uint16_t y,
    const uint16_t width, const uint16_t height)
{
    ASSERT(picture->width == 320 && x + width <= 320);
    ASSERT(y + height * 2 <= picture->height);
    return (SPRITE_VIEW) {
        .pixels = picture->pixels + y * 320 + x,
        .width = width,
        .height = height,
        .stride = 640,
    };
}

void Charge_Put(
    const CHARGE_DRAW *const draw, const SPRITE_VIEW sprite,
    const MATH16_VECTOR center, const int16_t x, const int16_t y,
    const int16_t color, const DRAW_BLEND blend)
{
    Draw_BattleSprite(
        &sprite, &draw->clip,
        Math16_Wrap(
            16 + draw->player * 320 + Math16_ToPixel(center.x) + draw->shift
            + x),
        Math16_Wrap(Math16_ToPixel(center.y) + y), color, blend, 0xffff);
}

void Charge_Init(const uint8_t characters[2])
{
    ASSERT(characters[0] < CHARACTER_COUNT && characters[1] < CHARACTER_COUNT);
    memcpy(m_Characters, characters, sizeof(m_Characters));
    for (size_t i = 0; i < CHARACTER_COUNT; i++) {
        m_Strategies[i]->init();
    }
}

void Charge_BeginRound(void)
{
    for (size_t i = 0; i < CHARACTER_COUNT; i++) {
        if (m_Strategies[i]->begin_round != nullptr) {
            m_Strategies[i]->begin_round();
        }
    }
}

static const CHARGE_STRATEGY *M_Strategy(const uint8_t player)
{
    return m_Strategies[m_Characters[player]];
}

CHARGE_RESULT Charge_Add(const uint8_t player, const MATH16_VECTOR center)
{
    ASSERT(player < 2);
    return M_Strategy(player)->add(player, center);
}

CHARGE_RESULT Charge_AddHyper(const uint8_t player, const MATH16_VECTOR center)
{
    ASSERT(player < 2);
    const CHARGE_STRATEGY *const strategy = M_Strategy(player);
    if (strategy->add_hyper == nullptr) {
        LOG_FATAL("No charge Hyper for character %u", m_Characters[player]);
    }
    return strategy->add_hyper(player, center);
}

void Charge_EndHyper(const uint8_t player)
{
    ASSERT(player < 2);
    const CHARGE_STRATEGY *const strategy = M_Strategy(player);
    if (strategy->end_hyper != nullptr) {
        strategy->end_hyper(player);
    }
}

CHARGE_RESULT Charge_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    ASSERT(player < 2);
    return M_Strategy(player)->update(player, center, boss);
}

CHARGE_HIT Charge_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const uint16_t result_frame,
    const int16_t foreground_shift)
{
    ASSERT(player < 2);
    const CHARGE_TARGET target = {
        .center = center,
        .radius = radius,
        .left = {
            Math16_Wrap(center.x - radius.x),
            Math16_Wrap(center.y - radius.y),
        },
        .right = {
            Math16_Wrap(center.x + radius.x),
            Math16_Wrap(center.y + radius.y),
        },
        .result_frame = result_frame,
        .foreground_shift = foreground_shift,
    };
    return M_Strategy(player)->hit(player, &target);
}

void Charge_Draw(
    const uint8_t player, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra, const uint16_t result_frame,
    const int16_t foreground_shift)
{
    ASSERT(player < 2);
    const CHARGE_DRAW draw = {
        .clip = { player * 320, 0, player * 320 + 319, 399 },
        .player = player,
        .frame = result_frame,
        .shift = foreground_shift,
    };
    M_Strategy(player)->draw(draw, normal, extra);
}
