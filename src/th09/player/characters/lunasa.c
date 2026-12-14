#include "th09/player/character.h"

// Lunasa's part of the player (pl15).

const PLAYER_CHARACTER g_PlayerCharacterLunasa = {
    .sht_path = "pl15.sht",
    .ecl_path = "pl15.ecl",
    .anm_paths = { "pl15.anm", "pl15b.anm" },
    .focus_effect = 37,
    .effect_types = { 9, 29, 14, 41, 22 },
    .hold_rise = 1.0f,
};
