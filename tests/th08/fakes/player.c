// Implements th08/player/character.h: shows fake_PlayerState as g_Player;
// there is no player to move, hit or graze.
#include "th08/player.h"

#include "tests/th08/fakes/fake.h"

PLAYER fake_PlayerState;
const PLAYER *const g_Player = &fake_PlayerState;

void Player_Reset(void)
{
}

RESULT Player_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    return OK;
}

PLAYER_RESULT Player_UpdateState(void)
{
    return (PLAYER_RESULT) {};
}

void Player_UpdateMove(void)
{
}

void Player_Remove(void)
{
}

float Player_GetAngleFrom(const VEC3 pos)
{
    return 0.0f;
}

PLAYER_CONTACT Player_CheckHit(const VEC3 pos, const VEC3 size)
{
    return PLAYER_CONTACT_NONE;
}

PLAYER_CONTACT Player_CheckHitIgnoringAreas(const VEC3 pos, const VEC3 size)
{
    return PLAYER_CONTACT_NONE;
}

PLAYER_CONTACT Player_CheckGraze(const VEC3 pos, const VEC3 size)
{
    return PLAYER_CONTACT_NONE;
}

void Player_CheckLaserHit(
    const VEC3 pos, const VEC3 size, const VEC3 origin, const float angle,
    const bool can_graze)
{
}

bool Player_TouchesCollectBox(const VEC3 pos, const VEC3 size)
{
    return false;
}

PLAYER_AREA *Player_AddHitArea(
    const VEC3 pos, const float width, const float height, const int32_t item,
    const int32_t frames_left)
{
    return &fake_PlayerState.hit_areas[0];
}

PLAYER_AREA *Player_AddHitAreaCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t frames_left, const int32_t item)
{
    return &fake_PlayerState.hit_areas[0];
}

PLAYER_AREA *Player_AddBombHitbox(
    const VEC3 pos, const float width, const float height, const int32_t damage,
    const int32_t frames_left)
{
    return &fake_PlayerState.bomb_hitboxes[0];
}

PLAYER_AREA *Player_AddBombHitboxCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t damage, const int32_t frames_left)
{
    return &fake_PlayerState.bomb_hitboxes[0];
}

bool Player_IsYoukai(void)
{
    return fake_PlayerState.youkai;
}

void Player_SetHomingTarget(const VEC3 pos)
{
}

void Player_SetAimTarget(const VEC3 pos)
{
}

void Player_MarkTargetFound(void)
{
}
