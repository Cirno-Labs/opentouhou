#include "th09/player/character.h"

// Yuuka's part of the player (pl09).

const PLAYER_CHARACTER g_PlayerCharacterYuuka = {
    .sht_path = "pl09.sht",
    .ecl_path = "pl09.ecl",
    .anm_paths = { "pl09.anm", "pl09b.anm" },
    .focus_effect = 29,
    .effect_types = { 15, 13, 20, 42, 28 },
    .hold_rise = 1.0f,
};
