#include "th09/player/character.h"

// Cirno's part of the player (pl05).

const PLAYER_CHARACTER g_PlayerCharacterCirno = {
    .sht_path = "pl05.sht",
    .ecl_path = "pl05.ecl",
    .anm_paths = { "pl05.anm", "pl05b.anm" },
    .focus_effect = 24,
    .effect_types = { 10, 29, 15, 41, 23 },
    .hold_rise = 1.0f,
};
