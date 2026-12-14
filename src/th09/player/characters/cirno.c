#include "th09/player/character.h"
#include "th09/session.h"

// Cirno's part of the player (pl05): the focus circle and her combo.

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = 25 - g_Session->rank.value / 2;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 5 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterCirno = {
    .sht_path = "pl05.sht",
    .ecl_path = "pl05.ecl",
    .anm_paths = { "pl05.anm", "pl05b.anm" },
    .focus_effect = 24,
    .effect_types = { 10, 29, 15, 41, 23 },
    .combo = M_SendCombo,
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
};
