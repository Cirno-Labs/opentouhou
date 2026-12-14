#include "th09/player/character.h"
#include "th09/session.h"

// Merlin's part of the player (pl14): a focus band that reaches across the
// play area, and a combo that spends less than it needs.

// Returns whether pos is within the focus effect's radius up or down.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const float dy = player->pos.y - pos.y;
    const float radius = player->effects.focus_character->radius;
    return dy * dy < radius * radius;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t rank = g_Session->rank.value;
    while (combo->extra_points >= 100 - rank * 3) {
        // ex_attack: send extra attack 25 from pos to the other side.
        combo->extra_points -= (28 - rank) * 5;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterMerlin = {
    .sht_path = "pl14.sht",
    .ecl_path = "pl14.ecl",
    .anm_paths = { "pl14.anm", "pl14b.anm" },
    .focus_effect = 36,
    .effect_types = { 9, 29, 14, 34, 22 },
    .combo = M_SendCombo,
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
