#include "th09/player/character.h"

// Medicine's part of the player (pl11).

const PLAYER_CHARACTER g_PlayerCharacterMedicine = {
    .sht_path = "pl11.sht",
    .ecl_path = "pl11.ecl",
    .anm_paths = { "pl11.anm", "pl11b.anm" },
    .focus_effect = 31,
    .effect_types = { 12, 10, 17, 40, 25 },
    .hold_rise = 1.0f,
};
