#include "th09/player/character.h"

// Merlin's part of the player (pl14).

const PLAYER_CHARACTER g_PlayerCharacterMerlin = {
    .sht_path = "pl14.sht",
    .ecl_path = "pl14.ecl",
    .anm_paths = { "pl14.anm", "pl14b.anm" },
    .focus_effect = 36,
    .effect_types = { 9, 29, 14, 34, 22 },
    .hold_rise = 1.0f,
};
