#include "th09/player/character.h"

// Reimu's part of the player (pl00).

const PLAYER_CHARACTER g_PlayerCharacterReimu = {
    .sht_path = "pl00.sht",
    .ecl_path = "pl00.ecl",
    .anm_paths = { "pl00.anm", "pl00b.anm" },
    .focus_effect = 10,
    .effect_types = { 10, 29, 15, 42, 23 },
    .hold_rise = 1.0f,
};
