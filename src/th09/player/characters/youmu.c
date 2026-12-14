#include "th09/player/character.h"

// Youmu's part of the player (pl03).

const PLAYER_CHARACTER g_PlayerCharacterYoumu = {
    .sht_path = "pl03.sht",
    .ecl_path = "pl03.ecl",
    .anm_paths = { "pl03.anm", "pl03b.anm" },
    .focus_effect = 18,
    .effect_types = { 10, 31, 15, 45, 23 },
    .hold_rise = 1.0f,
};
