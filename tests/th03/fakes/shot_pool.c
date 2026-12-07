#include "tests/th03/fakes/shot_pool.h"

#include "tests/th03/fakes/fake.h"

FAKE_SHOTS fake_Shots;

void ShotPool_Init(void)
{
    Fake_Called("ShotPool_Init");
}

void ShotPool_BeginRound(void)
{
    Fake_Called("ShotPool_BeginRound");
}

void ShotPool_Add(
    const uint8_t player, const MATH16_VECTOR center, const uint8_t pairs)
{
    Fake_Called("ShotPool_Add");
    fake_Shots.adds++;
    fake_Shots.pairs = pairs;
}

void ShotPool_Update(void)
{
    Fake_Called("ShotPool_Update");
}

void ShotPool_Draw(
    const PI_IMAGE *const pictures[2], const int16_t foreground_shift[2])
{
    Fake_Called("ShotPool_Draw");
}

uint8_t ShotPool_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const int16_t foreground_shift)
{
    Fake_Called("ShotPool_Hit");
    return 0;
}
