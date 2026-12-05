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
    return (CHARGE_RESULT) { .sound = -1 };
}

CHARGE_HIT Charge_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const uint16_t result_frame,
    const int16_t foreground_shift)
{
    Fake_Called("Charge_Hit");
    return (CHARGE_HIT) { .sound = -1 };
}

void Charge_Draw(
    const uint8_t player, const PI_IMAGE *const normal,
    const PI_IMAGE *const extra, const uint16_t result_frame,
    const int16_t foreground_shift)
{
    Fake_Called("Charge_Draw");
}
