#include "th09/player/character.h"
#include "th09/session.h"

// Lunasa's part of the player (pl15): a focus cross of two bands, up and
// down and across the play area.

// Returns whether pos is within the focus effect's radius across or up or
// down.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const float dx = player->pos.x - pos.x;
    const float dy = player->pos.y - pos.y;
    const float radius = player->effects.focus_character->radius;
    return dx * dx < radius * radius || dy * dy < radius * radius;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = 80 - g_Session->rank.value * 3;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 26 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterLunasa = {
    .sht_path = "pl15.sht",
    .ecl_path = "pl15.ecl",
    .anm_paths = { "pl15.anm", "pl15b.anm" },
    .focus_effect = 37,
    .effect_types = { 9, 29, 14, 41, 22 },
    .combo = M_SendCombo,
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
