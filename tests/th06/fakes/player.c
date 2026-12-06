// Implements th06/player.h: answers the aim and contact queries from
// fake_Player and records them there; there is no player to move.
#include "th06/player.h"

#include "tests/th06/fakes/fake.h"

PLAYER fake_PlayerState;
const PLAYER *const g_Player = &fake_PlayerState;
FAKE_PLAYER fake_Player;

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
    fake_Player.angle_from_count++;
    fake_Player.angle_from_pos = pos;
    return fake_Player.angle_from;
}

float Player_GetAngleTo(const VEC3 pos)
{
    return fake_Player.angle_to;
}

PLAYER_CONTACT Player_CheckHit(const VEC3 pos, const VEC3 size)
{
    fake_Player.hit_count++;
    fake_Player.hit_size = size;
    return fake_Player.hit;
}

PLAYER_CONTACT Player_CheckGraze(const VEC3 pos, const VEC3 size)
{
    fake_Player.graze_count++;
    return fake_Player.graze;
}

void Player_CheckLaserHit(
    const VEC3 pos, const VEC3 size, const VEC3 origin, const float angle,
    const bool can_graze)
{
    if (fake_Player.laser_hit_count < FAKE_MAX_CALLS) {
        fake_Player.laser_hits[fake_Player.laser_hit_count] =
            (FAKE_LASER_HIT) { pos, size, origin, angle, can_graze };
    }
    fake_Player.laser_hit_count++;
}

bool Player_TouchesGrazeBox(const VEC3 pos, const VEC3 size)
{
    if (fake_Player.graze_box_count < ITEM_COUNT) {
        fake_Player.graze_box_pos[fake_Player.graze_box_count] = pos;
        fake_Player.graze_box_size[fake_Player.graze_box_count] = size;
    }
    fake_Player.graze_box_count++;
    return pos.x == fake_Player.touch_x;
}

int32_t Player_CalcDamage(
    const VEC3 pos, const VEC3 size, bool *const hit_by_bomb)
{
    fake_Player.damage_count++;
    *hit_by_bomb = fake_Player.hit_by_bomb;
    return fake_Player.damage;
}

bool Player_IsBombing(void)
{
    return fake_Player.bombing;
}

void Player_SetHomingTarget(const VEC3 pos)
{
    fake_PlayerState.homing_target = pos;
}
