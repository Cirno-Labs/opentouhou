#include "th09/player/character.h"

// Marisa's part of the player (pl01).

const PLAYER_CHARACTER g_PlayerCharacterMarisa = {
    .sht_path = "pl01.sht",
    .ecl_path = "pl01.ecl",
    .anm_paths = { "pl01.anm", "pl01b.anm" },
    .focus_effect = 16,
    .effect_types = { 10, 29, 15, 42, 23 },
    .hold_rise = 1.0f,
};
