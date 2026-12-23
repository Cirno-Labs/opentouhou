// Implements th10/player/character.h: shows fake_PlayerState as g_Player;
// there is no player to move, and the hit tests answer from fake_Player.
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

PLAYER_CONTACT Player_CheckLaserHit(
    const VEC3 origin, const float angle, const float width, const float length)
{
    fake_Player.laser_tests++;
    fake_Player.laser.origin = origin;
    fake_Player.laser.angle = angle;
    fake_Player.laser.width = width;
    fake_Player.laser.length = length;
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
