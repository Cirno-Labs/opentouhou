#include "tests/th02/fakes/shot_pool.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

SHOT_POOL fake_Shots;
const SHOT_POOL *const g_ShotPool = &fake_Shots;

void ShotPool_Init(void)
{
    Fake_Called("ShotPool_Init");
}

void ShotPool_FreeAll(void)
{
    Fake_Called("ShotPool_FreeAll");
}

void ShotPool_BeginStage(uint8_t type)
{
    Fake_Called("ShotPool_BeginStage");
}

void ShotPool_Invalidate(bool reduce_effects)
{
    Fake_Called("ShotPool_Invalidate");
}

void ShotPool_Update(
    bool reduce_effects, uint32_t frame, const PATTERN_BANK *patterns)
{
    Fake_Called("ShotPool_Update");
}

void ShotPool_ResetTarget(void)
{
    Fake_Called("ShotPool_ResetTarget");
}

void ShotPool_SetWeaponLevel(uint8_t level)
{
    Fake_Called("ShotPool_SetWeaponLevel");
}

void ShotPool_SetTarget(ENTITY_POINT target)
{
    Fake_Called("ShotPool_SetTarget");
}

void ShotPool_Fire(
    uint8_t back, uint16_t keys, uint8_t type, ENTITY_POINT body,
    ENTITY_POINT option)
{
    Fake_Called("ShotPool_Fire");
}

int16_t ShotPool_Hit(
    SHOT_HIT_INPUT input, int16_t left, int16_t top, int16_t width,
    int16_t height)
{
    Fake_Called("ShotPool_Hit");
    return (int16_t)Fake_GetReturn("ShotPool_Hit", 0);
}

const SHOT_POOL_STRATEGY g_ShotPoolMobility = {};
const SHOT_POOL_STRATEGY g_ShotPoolDefense = {};
const SHOT_POOL_STRATEGY g_ShotPoolAttack = {};
