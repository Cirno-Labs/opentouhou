#include "th09/player/character.h"
#include "th09/session.h"

#include "core/math/common.h"

#include <math.h>

// Komachi's part of the player (pl12): shots aimed at the orb target, and
// the focus circle.

#define M_LEFT_OF_PLAY_AREA -144.0f

// Fires the shot on its frame at the orb target turned by the shot's
// angle, or straight up while the target is left of the play area.
static bool M_FireAimed(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (frame != shot->frame) {
        return false;
    }
    const VEC3 target = g_Players[side].orb_target;
    float angle = Player_GetAngleFrom(side, target) + shot->angle;
    if (target.x < M_LEFT_OF_PLAY_AREA) {
        angle = -MATH_HALF_PI;
    }
    Player_FireShot(side, bullet, shot);
    bullet->velocity.x = cosf(angle) * shot->speed;
    bullet->velocity.y = sinf(angle) * shot->speed;
    bullet->angle = angle;
    return true;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = (40 - g_Session->rank.value) * 4;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 20 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterKomachi = {
    .sht_path = "pl12.sht",
    .ecl_path = "pl12.ecl",
    .anm_paths = { "pl12.anm", "pl12b.anm" },
    .focus_effect = 32,
    .effect_types = { 12, 10, 17, 41, 25 },
    .combo = M_SendCombo,
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
    .shots = { .fire = { [7] = M_FireAimed } },
};
