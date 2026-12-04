// Implements th07/player/player.h: answers the aim and contact
// queries from fake_Player and records them there; there is no player to
// move.
#include "th07/player.h"

#include "tests/th07/fakes/fake.h"

#include "core/base/utils.h"

PLAYER g_Player;
FAKE_PLAYER fake_Player;

RESULT Player_Register(void)
{
    return fake_Player.on_register != nullptr ? fake_Player.on_register() : OK;
}

void Player_Remove(void)
{
    if (fake_Player.on_remove != nullptr) {
        fake_Player.on_remove();
    }
}

float Player_AngleFrom(const VEC3 pos)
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

void Player_EndBorder(void)
{
    fake_Player.border_ends++;
}

static PLAYER_CLEAR_AREA *M_AddClearArea(void)
{
    const int32_t index = MIN(fake_Player.clear_area_count, FAKE_MAX_CALLS - 1);
    fake_Player.clear_area_count++;
    fake_Player.clear_areas[index] = (PLAYER_CLEAR_AREA) {};
    return &fake_Player.clear_areas[index];
}

PLAYER_CLEAR_AREA *Player_AddClearArea(
    const VEC3 pos, const float width, const float height, const ITEM_TYPE item)
{
    return M_AddClearArea();
}

PLAYER_CLEAR_AREA *Player_AddClearCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t frames, const ITEM_TYPE item)
{
    return M_AddClearArea();
}

void Player_EndBomb(void)
{
    g_Player.bomb.running = false;
}

void Player_BecomeInvulnerable(void)
{
    g_Player.state.value = PLAYER_INVULNERABLE;
}

void Player_SetSpeedScale(const float scale)
{
    g_Player.move.speed_scale_y = scale;
    g_Player.move.speed_scale_x = scale;
}

void Player_SetHomingTarget(const VEC3 pos)
{
    g_Player.homing_target = pos;
}

void Player_SetAimTarget(const VEC3 pos)
{
    g_Player.aim_target = pos;
}

void Player_MarkTargetFound(void)
{
    g_Player.target_found = true;
}
