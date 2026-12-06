#include "tests/th03/fakes/charge.h"

#include "tests/th03/fakes/fake.h"

FAKE_CHARGE fake_Charge;

void Charge_Init(const uint8_t characters[2])
{
    Fake_Called("Charge_Init");
}

void Charge_BeginRound(void)
{
    Fake_Called("Charge_BeginRound");
}

CHARGE_RESULT Charge_Add(const uint8_t player, const MATH16_VECTOR center)
{
    Fake_Called("Charge_Add");
    fake_Charge.adds++;
    return fake_Charge.add;
}

CHARGE_RESULT Charge_AddHyper(const uint8_t player, const MATH16_VECTOR center)
{
    Fake_Called("Charge_AddHyper");
    fake_Charge.hypers++;
    return fake_Charge.add_hyper;
}

void Charge_EndHyper(const uint8_t player)
{
    Fake_Called("Charge_EndHyper");
    fake_Charge.hyper_ends++;
}

CHARGE_RESULT Charge_Update(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR *const boss)
{
    Fake_Called("Charge_Update");
    return (CHARGE_RESULT) { .sound = AUDIO_EFFECT_NONE };
}

CHARGE_HIT Charge_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const uint16_t result_frame,
    const int16_t foreground_shift)
{
    Fake_Called("Charge_Hit");
    return (CHARGE_HIT) { .sound = AUDIO_EFFECT_NONE };
}

void Charge_Draw(
    const uint8_t player, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra, const uint16_t result_frame,
    const int16_t foreground_shift)
{
    Fake_Called("Charge_Draw");
}

const CHARGE_STRATEGY g_ChargeReimu = {};
const CHARGE_STRATEGY g_ChargeMima = {};
const CHARGE_STRATEGY g_ChargeMarisa = {};
const CHARGE_STRATEGY g_ChargeEllen = {};
const CHARGE_STRATEGY g_ChargeKotohime = {};
const CHARGE_STRATEGY g_ChargeKana = {};
const CHARGE_STRATEGY g_ChargeRikako = {};
const CHARGE_STRATEGY g_ChargeChiyuri = {};
const CHARGE_STRATEGY g_ChargeYumemi = {};

void Charge_Advance(MATH16_VECTOR *const center, const MATH16_VECTOR velocity)
{
    Fake_Called("Charge_Advance");
}

bool Charge_Outside(const MATH16_VECTOR center, const int16_t radius)
{
    Fake_Called("Charge_Outside");
    return false;
}

bool Charge_Overlap(
    const MATH16_VECTOR center, const MATH16_VECTOR left,
    const MATH16_VECTOR right, const int16_t margin)
{
    Fake_Called("Charge_Overlap");
    return false;
}

void Charge_Circle(
    const uint8_t player, const MATH16_VECTOR left, const MATH16_VECTOR radius,
    const int16_t shift)
{
    Fake_Called("Charge_Circle");
}

SPRITE_VIEW Charge_View(
    const PI_IMAGE *const picture, const uint16_t x, const uint16_t y,
    const uint16_t width, const uint16_t height)
{
    Fake_Called("Charge_View");
    return (SPRITE_VIEW) {};
}

void Charge_Put(
    const CHARGE_DRAW *const draw, const SPRITE_VIEW sprite,
    const MATH16_VECTOR center, const int16_t x, const int16_t y,
    const int16_t color, const DRAW_BLEND blend)
{
    Fake_Called("Charge_Put");
}
