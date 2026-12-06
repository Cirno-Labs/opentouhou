// Implements th07/player/character.h: answers the aim and contact
// queries from fake_Player and the damage queries from fake_PlayerShots,
// and records them there; there is no player to move.
#include "th07/player.h"

#include "tests/th07/fakes/fake.h"
#include "th07/session.h"

#include "core/base/utils.h"

PLAYER fake_PlayerState;
const PLAYER *const g_Player = &fake_PlayerState;
FAKE_PLAYER fake_Player;
FAKE_PLAYER_SHOTS fake_PlayerShots;

RESULT Player_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    return fake_Player.on_register != nullptr ? fake_Player.on_register() : OK;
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
    if (fake_Player.on_remove != nullptr) {
        fake_Player.on_remove();
    }
}

float Player_GetAngleFrom(const VEC3 pos)
{
    fake_Player.angle_from_count++;
    fake_Player.angle_from_pos = pos;
    return fake_Player.angle_from;
}

PLAYER_CONTACT Player_CheckHit(const VEC3 pos, const VEC3 size)
{
    const int32_t index = MIN(fake_Player.hit_count, FAKE_MAX_CALLS - 1);
    fake_Player.hits[index] = (FAKE_CONTACT) { pos, size };
    fake_Player.hit_count++;
    return fake_Player.hit;
}

PLAYER_CONTACT Player_CheckGraze(const VEC3 pos, const VEC3 size)
{
    const int32_t index = MIN(fake_Player.graze_count, FAKE_MAX_CALLS - 1);
    fake_Player.grazes[index] = (FAKE_CONTACT) { pos, size };
    fake_Player.graze_count++;
    return fake_Player.graze;
}

void Player_CheckLaserHit(
    const VEC3 pos, const VEC3 size, const VEC3 origin, const float angle,
    const bool can_graze)
{
    const int32_t index = MIN(fake_Player.laser_hit_count, FAKE_MAX_CALLS - 1);
    fake_Player.laser_hits[index] =
        (FAKE_LASER_HIT) { pos, size, origin, angle, can_graze };
    fake_Player.laser_hit_count++;
}

bool Player_TouchesCollectBox(const VEC3 pos, const VEC3 size)
{
    const int32_t index = MIN(fake_Player.collect_box_count, ITEM_COUNT - 1);
    fake_Player.collect_boxes[index] = (FAKE_CONTACT) { pos, size };
    fake_Player.collect_box_count++;
    return pos.x == fake_Player.touch_x;
}

void Player_StartBorder(void)
{
    fake_Player.border_starts++;
}

// Keeps the cherry and the plus of the real Player_AddCherry, which the
// item, enemy and script tests check, without the full popup.
void Player_AddCherry(const int32_t amount)
{
    Session_AddCherry(amount);
    if (amount > 0 && fake_PlayerState.border_state == PLAYER_BORDER_NONE
        && Session_FillBorder(amount)) {
        Player_StartBorder();
    }
}

void Player_AddCherryNoPlus(const int32_t amount)
{
    Session_AddCherry(amount);
}

void Player_EndBorder(void)
{
    fake_Player.border_ends++;
}

bool Player_IsBombing(void)
{
    return fake_Player.bombing;
}

void Player_SetHomingTarget(const VEC3 pos)
{
    fake_PlayerState.homing_target = pos;
}

void Player_SetAimTarget(const VEC3 pos)
{
    fake_PlayerState.aim_target = pos;
}

void Player_MarkTargetFound(void)
{
    fake_PlayerState.target_found = true;
}

int32_t Player_CalcDamage(
    const VEC3 pos, const VEC3 size, bool *const hit_by_bomb)
{
    fake_PlayerShots.damage_count++;
    if (fake_PlayerShots.on_calc_damage != nullptr) {
        return fake_PlayerShots.on_calc_damage(pos, size, hit_by_bomb);
    }
    *hit_by_bomb = fake_PlayerShots.hit_by_bomb;
    return fake_PlayerShots.damage;
}
