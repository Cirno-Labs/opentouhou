#include "th09/player/character.h"

// Lyrica's part of the player (pl06).

const PLAYER_CHARACTER g_PlayerCharacterLyrica = {
    .sht_path = "pl06.sht",
    .ecl_path = "pl06.ecl",
    .anm_paths = { "pl06.anm", "pl06b.anm" },
    .focus_effect = 27,
    .effect_types = { 9, 29, 14, 41, 22 },
    .hold_rise = 1.0f,
};
