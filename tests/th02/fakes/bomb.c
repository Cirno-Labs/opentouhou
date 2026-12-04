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

void Bomb_Activate(void)
{
    Fake_Called("Bomb_Activate");
}

void Bomb_Invalidate(const BOMB_ASSETS *assets)
{
    Fake_Called("Bomb_Invalidate");
}

void Bomb_Update(
    const BOMB_ASSETS *assets, uint8_t *slowdown, bool reduce_effects,
    const uint8_t *transition_tail, bool fix_transition_overread)
{
    Fake_Called("Bomb_Update");
}
