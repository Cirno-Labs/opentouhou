#include "th09/player/character.h"

// Eiki's part of the player (pl13).

const PLAYER_CHARACTER g_PlayerCharacterEiki = {
    .sht_path = "pl13.sht",
    .ecl_path = "pl13.ecl",
    .anm_paths = { "pl13.anm", "pl13b.anm" },
    .focus_effect = 33,
    .effect_types = { 14, 12, 19, 44, 27 },
    .hold_rise = 1.0f,
};
