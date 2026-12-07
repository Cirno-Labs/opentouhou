#include "tests/th02/fakes/bullet_pool.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

BULLET_POOL fake_Bullets;

void BulletPool_Init(void)
{
    Fake_Called("BulletPool_Init");
}

void BulletPool_BeginStage(int8_t difficulty)
{
    Fake_Called("BulletPool_BeginStage");
}

void BulletPool_AddPellets(
    uint8_t back, int16_t left, int16_t top, uint8_t angle, uint8_t pattern,
    int16_t speed)
{
    Fake_Called("BulletPool_AddPellets");
}

void BulletPool_AddSprites(
    uint8_t back, int16_t left, int16_t top, uint8_t angle, uint8_t motion,
    int16_t image, int16_t speed)
{
    Fake_Called("BulletPool_AddSprites");
}

void BulletPool_Invalidate(void)
{
    Fake_Called("BulletPool_Invalidate");
}

void BulletPool_RemoveAll(void)
{
    Fake_Called("BulletPool_RemoveAll");
}

void BulletPool_Update(
    uint32_t frame, const PATTERN_BANK *patterns, const BULLET_IMAGES *images)
{
    Fake_Called("BulletPool_Update");
}

void BulletPool_SetMotion(int16_t motion_a, int16_t motion_b)
{
    Fake_Called("BulletPool_SetMotion");
}

void BulletPool_SetTurnLimit(int16_t turn_limit)
{
    Fake_Called("BulletPool_SetTurnLimit");
}

void BulletPool_SetBombing(bool bombing)
{
    Fake_Called("BulletPool_SetBombing");
}

void BulletPool_SetSpawnLayers(uint8_t multiplier)
{
    Fake_Called("BulletPool_SetSpawnLayers");
}
