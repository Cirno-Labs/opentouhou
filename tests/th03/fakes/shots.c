#include "tests/th03/fakes/shots.h"

#include "tests/th03/fakes/fake.h"

FAKE_SHOTS fake_Shots;

void Shots_Init(void)
{
    Fake_Called("Shots_Init");
}

void Shots_BeginRound(void)
{
    Fake_Called("Shots_BeginRound");
}

void Shots_Add(
    const uint8_t player, const MATH16_VECTOR center, const uint8_t pairs)
{
    Fake_Called("Shots_Add");
    fake_Shots.adds++;
    fake_Shots.pairs = pairs;
}

void Shots_Update(void)
{
    Fake_Called("Shots_Update");
}

void Shots_Draw(
    const PI_IMAGE *const pictures[2], const int16_t foreground_shift[2])
{
    Fake_Called("Shots_Draw");
}

uint8_t Shots_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const int16_t foreground_shift)
{
    Fake_Called("Shots_Hit");
    return 0;
}
