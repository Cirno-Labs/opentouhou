#include "th09/player/character.h"
#include "th09/session.h"

// Eiki's part of the player (pl13): the focus circle.

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 21 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterEiki = {
    .sht_path = "pl13.sht",
    .ecl_path = "pl13.ecl",
    .anm_paths = { "pl13.anm", "pl13b.anm" },
    .focus_effect = 33,
    .effect_types = { 14, 12, 19, 44, 27 },
    .combo = M_SendCombo,
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
};
