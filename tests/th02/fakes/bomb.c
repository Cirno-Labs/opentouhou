#include "tests/th02/fakes/bomb.h"

#include "tests/th02/fakes/fake.h"

BOMB fake_Bomb;
const BOMB *const g_Bomb = &fake_Bomb;

void Bomb_Init(void)
{
    Fake_Called("Bomb_Init");
}

void Bomb_BeginStage(void)
{
    Fake_Called("Bomb_BeginStage");
}

bool Bomb_Activate(void)
{
    Fake_Called("Bomb_Activate");
    return Fake_GetReturn("Bomb_Activate", 0) != 0;
}

void Bomb_Invalidate(const BOMB_ASSETS *assets)
{
    Fake_Called("Bomb_Invalidate");
}

bool Bomb_Update(
    const BOMB_ASSETS *assets, uint8_t *slowdown, bool reduce_effects,
    const uint8_t *transition_tail, bool fix_transition_overread)
{
    Fake_Called("Bomb_Update");
    return Fake_GetReturn("Bomb_Update", 0) != 0;
}

const BOMB_STRATEGY g_BombMobility = {};
const BOMB_STRATEGY g_BombDefense = {};
const BOMB_STRATEGY g_BombAttack = {};

void Bomb_Circle(
    const BOMB_ASSETS *assets, int16_t scroll, int16_t radius,
    uint8_t first_angle, bool erase, uint8_t color)
{
    Fake_Called("Bomb_Circle");
}

void Bomb_Particles(
    const BOMB_ASSETS *assets, int16_t scroll_line, uint8_t color)
{
    Fake_Called("Bomb_Particles");
}

void Bomb_Transition(
    const BOMB_ASSETS *assets, int16_t scroll_line,
    const uint8_t *transition_tail, bool fix_transition_overread, uint8_t color)
{
    Fake_Called("Bomb_Transition");
}

void Bomb_PutIllustration(
    const BOMB_ASSETS *assets, int16_t scroll, int16_t left, int16_t top)
{
    Fake_Called("Bomb_PutIllustration");
}

void Bomb_Smear(
    const BOMB_ASSETS *assets, int16_t scroll, int16_t left, int16_t bottom,
    uint8_t color)
{
    Fake_Called("Bomb_Smear");
}
