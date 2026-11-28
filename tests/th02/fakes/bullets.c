#include "tests/th02/fakes/bullets.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

BULLETS fake_Bullets;
const BULLETS *const g_Bullets = &fake_Bullets;

void Bullets_Init(void)
{
    Fake_Called("Bullets_Init");
}

void Bullets_ResetStage(int8_t rank, bool reduce_effects)
{
    Fake_Called("Bullets_ResetStage");
}

void Bullets_AddPellets(
    uint8_t back, int16_t left, int16_t top, uint8_t angle, uint8_t pattern,
    int16_t speed)
{
    Fake_Called("Bullets_AddPellets");
}

void Bullets_AddSprites(
    uint8_t back, int16_t left, int16_t top, uint8_t angle, uint8_t motion,
    int16_t image, int16_t speed)
{
    Fake_Called("Bullets_AddSprites");
}

void Bullets_Invalidate(PLAYFIELD_PAGES pages)
{
    Fake_Called("Bullets_Invalidate");
}

void Bullets_RemoveAll(PLAYFIELD_PAGES pages)
{
    Fake_Called("Bullets_RemoveAll");
}

void Bullets_Update(
    PLAYFIELD_PAGES pages, uint32_t frame, const PATTERN_BANK *patterns,
    const BULLET_IMAGES *images)
{
    Fake_Called("Bullets_Update");
}

void Bullets_SetMotion(int16_t motion_a, int16_t motion_b)
{
    Fake_Called("Bullets_SetMotion");
}

void Bullets_SetTurnLimit(int16_t turn_limit)
{
    Fake_Called("Bullets_SetTurnLimit");
}

void Bullets_SetSpawnLayers(uint8_t multiplier)
{
    Fake_Called("Bullets_SetSpawnLayers");
}
