#include "tests/th02/fakes/enemies.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

ENEMIES fake_Enemies;
const ENEMIES *const g_Enemies = &fake_Enemies;

void Enemies_Init(void)
{
    Fake_Called("Enemies_Init");
    memset(&fake_Enemies, 0, sizeof(fake_Enemies));
}

void Enemies_ResetStage(void)
{
    Fake_Called("Enemies_ResetStage");
}

void Enemies_Add(
    const uint8_t back, const int16_t left, const int16_t top,
    const uint8_t slot, const int16_t formation)
{
    Fake_Called("Enemies_Add");
}

void Enemies_Spawn(
    const STAGE_DATA *const data, const uint8_t back, const int16_t rows,
    const uint8_t midboss_active)
{
    Fake_Called("Enemies_Spawn");
}

void Enemies_Invalidate(const PLAYFIELD_PAGES pages)
{
    Fake_Called("Enemies_Invalidate");
}

void Enemies_RemoveAll(void)
{
    Fake_Called("Enemies_RemoveAll");
    fake_Enemies.count = 0;
}

void Enemies_Update(
    const PLAYFIELD_PAGES pages, const uint8_t scrolled,
    const STAGE_DATA *const data, const PATTERN_BANK *const patterns,
    const uint32_t frame, const uint8_t rank, const uint8_t bomb_frame_mask)
{
    Fake_Called("Enemies_Update");
}
