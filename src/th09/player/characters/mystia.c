#include "th09/player/character.h"
#include "th09/session.h"

// Mystia's part of the player (pl07): a focus circle above her, and a
// combo whose attacks cost spirit points too.

// Returns whether pos is within the focus effect's radius of a point 1.5
// radii above the player.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const float radius = player->effects.focus_character->radius;
    const float dx = player->pos.x - pos.x;
    const float dy = player->pos.y - pos.y - radius * 1.5f;
    return dx * dx + dy * dy < radius * radius;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = 200 - g_Session->rank.value * 3;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 6 from pos to the other side.
        combo->extra_points -= cost;
        combo->spirit_points -= 5;
        if (combo->spirit_points < 0) {
            combo->spirit_points = 0;
        }
    }
}

const PLAYER_CHARACTER g_PlayerCharacterMystia = {
    .sht_path = "pl07.sht",
    .ecl_path = "pl07.ecl",
    .anm_paths = { "pl07.anm", "pl07b.anm" },
    .focus_effect = 25,
    .effect_types = { 12, 10, 17, 43, 25 },
    .combo = M_SendCombo,
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
