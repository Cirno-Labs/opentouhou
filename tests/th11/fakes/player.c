// Fakes th11/player/character.h, answering from fake_Player and logging.
#include "tests/th11/fakes/fake.h"
#include "th11/player/character.h"
#include "th11/session.h"

PLAYER fake_PlayerState;
FAKE_PLAYER fake_Player;
const PLAYER *const g_Player = &fake_PlayerState;
int32_t fake_PlayerUpdates;

void Player_Reset(void)
{
}

RESULT Player_Register(void)
{
    Fake_Log("player");
    return Session_SetPowerLimits(400, 100);
}

void Player_Remove(void)
{
    Fake_Log("~player");
}

void Player_StartGame(void)
{
    Fake_Log("player.game");
    fake_Player.game_power = g_Session->player.power;
}

void Player_StartStage(void)
{
    Fake_Log("player.start");
}

void Player_ClearStage(void)
{
    Fake_Log("player.clear");
}

void Player_Update(void)
{
    fake_PlayerUpdates++;
}

PLAYER_MOVEMENT *Player_GetMovement(void)
{
    return &fake_PlayerState.movement;
}

PLAYER_SHOTS *Player_GetShots(void)
{
    return &fake_PlayerState.shots;
}

void Player_SetFlags(const uint32_t clear, const uint32_t set)
{
}

void Player_SetMode(const PLAYER_MODE mode)
{
}

void Player_SetInvulnerableFrames(const int32_t frames)
{
}

void Player_BeginCollision(void)
{
}

int32_t Player_TakeHit(void)
{
    fake_Player.hits++;
    return PLAYER_CONTACT_HIT;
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
