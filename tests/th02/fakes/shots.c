#include "tests/th02/fakes/shots.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

SHOTS fake_Shots;
const SHOTS *const g_Shots = &fake_Shots;

void Shots_Init(void)
{
    Fake_Called("Shots_Init");
}

void Shots_FreeAll(void)
{
    Fake_Called("Shots_FreeAll");
}

void Shots_BeginStage(uint8_t type)
{
    Fake_Called("Shots_BeginStage");
}

void Shots_Invalidate(bool reduce_effects)
{
    Fake_Called("Shots_Invalidate");
}

void Shots_Update(
    bool reduce_effects, uint32_t frame, const PATTERN_BANK *patterns)
{
    Fake_Called("Shots_Update");
}

void Shots_ResetTarget(void)
{
    Fake_Called("Shots_ResetTarget");
}

void Shots_SetWeaponLevel(uint8_t level)
{
    Fake_Called("Shots_SetWeaponLevel");
}

void Shots_SetTarget(ENTITY_POINT target)
{
    Fake_Called("Shots_SetTarget");
}

void Shots_Fire(
    uint8_t back, uint16_t keys, uint8_t type, ENTITY_POINT body,
    ENTITY_POINT option)
{
    Fake_Called("Shots_Fire");
}

int16_t Shots_Hit(
    SHOT_HIT_INPUT input, int16_t left, int16_t top, int16_t width,
    int16_t height)
{
    Fake_Called("Shots_Hit");
    return (int16_t)Fake_GetReturn("Shots_Hit", 0);
}
