// Implements th10/player/character.h: shows fake_PlayerState as g_Player;
// there is no player to move, and the hit test answers from fake_Player.
#include "th10/player.h"

#include "tests/th10/fakes/fake.h"

PLAYER fake_PlayerState;
FAKE_PLAYER fake_Player;
const PLAYER *const g_Player = &fake_PlayerState;

void Player_Reset(void)
{
}

RESULT Player_Register(void)
{
    return OK;
}

void Player_Remove(void)
{
}

void Player_Update(void)
{
}

PLAYER_CONTACT Player_CheckHit(const VEC3 pos, const VEC3 size)
{
    fake_Player.hit_tests++;
    return fake_Player.contact;
}

int32_t Player_CalcDamage(const VEC3 pos, const VEC3 size)
{
    return 0;
}

void Player_RefreshPower(void)
{
}

void Player_SetHomingTarget(const PLAYER_TARGET *const target)
{
}

PLAYER_DAMAGE_SOURCE *Player_AddDamageSource(
    PLAYER *const player, const VEC3 pos, const float radius,
    const float growth, const int32_t frames, const int32_t damage)
{
    return nullptr;
}
