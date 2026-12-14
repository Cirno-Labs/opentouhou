#include "th09/player/character.h"
#include "th09/session.h"

#include "stg/angle.h"

#include <math.h>

// Aya's part of the player (pl10): shots that curl either way as they
// slow down, and the focus arc.

#define M_CURL 0.07853982f // pi / 40 a frame
#define M_SLOWING 0.96f

// Turns the bullet by turn and slows it down.
static void M_Curl(PLAYER_BULLET *const bullet, const float turn)
{
    const float angle = Angle_AddNormalize(bullet->angle, turn);
    const float speed = bullet->speed * M_SLOWING;
    bullet->angle = angle;
    bullet->speed = speed;
    bullet->velocity.x = cosf(angle) * speed;
    bullet->velocity.y = sinf(angle) * speed;
}

static bool M_CurlRight(
    [[maybe_unused]] const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    M_Curl(bullet, M_CURL);
    return false;
}

static bool M_CurlLeft(
    [[maybe_unused]] const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    M_Curl(bullet, -M_CURL);
    return false;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = (25 - g_Session->rank.value) * 4;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 18 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterAya = {
    .sht_path = "pl10.sht",
    .ecl_path = "pl10.ecl",
    .anm_paths = { "pl10.anm", "pl10b.anm" },
    .focus_effect = 30,
    .effect_types = { 13, 11, 18, 40, 26 },
    .combo = M_SendCombo,
    .is_near = Player_IsInFocusArc,
    .hold_rise = 1.0f,
    .shots = { .update = { [6] = M_CurlRight, [7] = M_CurlLeft } },
};
