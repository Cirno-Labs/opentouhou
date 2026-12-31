// Implements th11/player/character.h: shows fake_PlayerState as g_Player,
// which only a test moves, and answers the circle test from fake_Player.
#include "tests/th11/fakes/fake.h"
#include "th11/player/character.h"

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

void Player_StartStage(void)
{
}

void Player_Update(void)
{
}

PLAYER_MOVEMENT *Player_GetMovement(void)
{
    return &fake_PlayerState.movement;
}

PLAYER_SHOTS *Player_GetShots(void)
{
    return &fake_PlayerState.shots;
}

void Player_BeginCollision(void)
{
}

int32_t Player_CheckRectangle(const VEC3 pos, const VEC2 size)
{
    return 0;
}

int32_t Player_CheckCircle(const VEC3 pos, const float radius)
{
    fake_Player.circle_tests++;
    fake_Player.last_radius = radius;
    return fake_Player.contact;
}
