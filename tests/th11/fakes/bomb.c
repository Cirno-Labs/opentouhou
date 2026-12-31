// Fakes th11/bomb.h, answering from fake_Bomb. Register keeps the input
// in fake_BombState, and Remove takes it away.
#include "th11/bomb.h"

#include "tests/th11/fakes/fake.h"

BOMB fake_BombState;
FAKE_BOMB fake_Bomb;
const BOMB *const g_Bomb = &fake_BombState;
const BOMB_STRATEGY g_BombYukari;
const BOMB_STRATEGY g_BombSuika;
const BOMB_STRATEGY g_BombAya;
const BOMB_STRATEGY g_BombAlice;
const BOMB_STRATEGY g_BombPatchouli;
const BOMB_STRATEGY g_BombNitori;

RESULT Bomb_Register(const BOMB_INPUT *const input)
{
    Fake_Log("bomb");
    fake_BombState.input = input;
    return OK;
}

void Bomb_Remove(void)
{
    Fake_Log("~bomb");
    fake_BombState.input = nullptr;
}

BOMB_START Bomb_Start(void)
{
    if (fake_BombState.running) {
        return BOMB_BUSY;
    }
    fake_BombState.running = true;
    return BOMB_STARTED;
}

int32_t Bomb_CalcDamage(const VEC3 pos, const VEC3 full_size)
{
    fake_Bomb.damage_calls++;
    fake_Bomb.last_damage_size = full_size;
    return fake_Bomb.damage;
}

ANM_ID Bomb_Spawn(const int32_t script, const VEC3 pos)
{
    return 0;
}

void Bomb_ClearCircle(
    const BOMB_INPUT *const input, const VEC3 pos, const float radius)
{
}

void Bomb_ApplyEffects(BOMB *const bomb, const BOMB_INPUT *const input)
{
}
