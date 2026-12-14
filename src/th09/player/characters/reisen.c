#include "th09/player/character.h"

// Reisen's part of the player (pl04).

const PLAYER_CHARACTER g_PlayerCharacterReisen = {
    .sht_path = "pl04.sht",
    .ecl_path = "pl04.ecl",
    .anm_paths = { "pl04.anm", "pl04b.anm" },
    .focus_effect = 26,
    .effect_types = { 10, 29, 15, 38, 23 },
    .hold_rise = 1.5f,
};
