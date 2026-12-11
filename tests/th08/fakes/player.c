// Implements th08/player/character.h: shows fake_PlayerState as g_Player;
// there is no player to move, the hit tests answer from fake_Player and
// the areas start in fake_PlayerState.
#include "th08/player.h"

#include "tests/th08/fakes/fake.h"

#include <string.h>

PLAYER fake_PlayerState;
FAKE_PLAYER fake_Player;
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
    fake_Player.hit_count++;
    return fake_Player.hit;
}

PLAYER_CONTACT Player_CheckHitAreas(const VEC3 pos, const VEC3 size)
{
    return fake_Player.area;
}

PLAYER_CONTACT Player_CheckHitIgnoringAreas(const VEC3 pos, const VEC3 size)
{
    return PLAYER_CONTACT_NONE;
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
}

bool Player_TouchesCollectBox(const VEC3 pos, const VEC3 size)
{
    return fake_Player.collects;
}

// Starts the next area of areas, counted by count.
static PLAYER_AREA *M_AddArea(
    PLAYER_AREA *const areas, int32_t *const count, const VEC3 pos,
    const int32_t frames_left)
{
    PLAYER_AREA *const area = &areas[*count % PLAYER_AREA_COUNT];
    (*count)++;
    memset(area, 0, sizeof(*area));
    area->x = pos.x;
    area->y = pos.y;
    area->frames_left = frames_left;
    area->damage_interval = 1;
    area->active = true;
    return area;
}

PLAYER_AREA *Player_AddHitArea(
    const VEC3 pos, const float width, const float height, const int32_t item,
    const int32_t frames_left)
{
    PLAYER_AREA *const area = M_AddArea(
        fake_PlayerState.hit_areas, &fake_Player.hit_area_count, pos,
        frames_left);
    area->width = width;
    area->height = height;
    area->item = item;
    return area;
}

PLAYER_AREA *Player_AddHitAreaCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t frames_left, const int32_t item)
{
    PLAYER_AREA *const area = M_AddArea(
        fake_PlayerState.hit_areas, &fake_Player.hit_area_count, pos,
        frames_left);
    area->radius = radius;
    area->radius_growth = growth;
    area->item = item;
    return area;
}

PLAYER_AREA *Player_AddBombHitbox(
    const VEC3 pos, const float width, const float height, const int32_t damage,
    const int32_t frames_left)
{
    PLAYER_AREA *const area = M_AddArea(
        fake_PlayerState.bomb_hitboxes, &fake_Player.bomb_hitbox_count, pos,
        frames_left);
    area->width = width;
    area->height = height;
    area->damage = damage;
    return area;
}

PLAYER_AREA *Player_AddBombHitboxCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t damage, const int32_t frames_left)
{
    PLAYER_AREA *const area = M_AddArea(
        fake_PlayerState.bomb_hitboxes, &fake_Player.bomb_hitbox_count, pos,
        frames_left);
    area->radius = radius;
    area->radius_growth = growth;
    area->damage = damage;
    return area;
}

bool Player_IsYoukai(void)
{
    return fake_PlayerState.youkai;
}

PLAYER_OPTION *Player_GetBombOption(const int32_t index)
{
    return &fake_PlayerState.options[index];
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
