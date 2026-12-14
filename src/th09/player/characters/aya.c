#include "th09/player/character.h"

// Aya's part of the player (pl10).

const PLAYER_CHARACTER g_PlayerCharacterAya = {
    .sht_path = "pl10.sht",
    .ecl_path = "pl10.ecl",
    .anm_paths = { "pl10.anm", "pl10b.anm" },
    .focus_effect = 30,
    .effect_types = { 13, 11, 18, 40, 26 },
    .hold_rise = 1.0f,
};
