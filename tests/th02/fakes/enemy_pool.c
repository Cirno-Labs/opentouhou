#include "tests/th02/fakes/enemy_pool.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

ENEMY_POOL fake_Enemies;

void EnemyPool_Init(void)
{
    Fake_Called("EnemyPool_Init");
    memset(&fake_Enemies, 0, sizeof(fake_Enemies));
}

void EnemyPool_BeginStage(void)
{
    Fake_Called("EnemyPool_BeginStage");
}

void EnemyPool_Spawn(
    const STAGE_DATA *const data, const uint8_t back, const int16_t rows,
    const uint8_t midboss_active)
{
    Fake_Called("EnemyPool_Spawn");
}

void EnemyPool_Invalidate(void)
{
    Fake_Called("EnemyPool_Invalidate");
}

void EnemyPool_RemoveAll(void)
{
    Fake_Called("EnemyPool_RemoveAll");
    fake_Enemies.count = 0;
}

void EnemyPool_Update(
    const uint8_t scrolled, const STAGE_DATA *const data,
    const PATTERN_BANK *const patterns, const uint32_t frame,
    const uint8_t difficulty, const uint8_t bomb_frame_mask)
{
    Fake_Called("EnemyPool_Update");
}
