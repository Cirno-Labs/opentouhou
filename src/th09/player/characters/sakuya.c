#include "th09/player/character.h"

// Sakuya's part of the player (pl02).

const PLAYER_CHARACTER g_PlayerCharacterSakuya = {
    .sht_path = "pl02.sht",
    .ecl_path = "pl02.ecl",
    .anm_paths = { "pl02.anm", "pl02b.anm" },
    .focus_effect = 17,
    .effect_types = { 19, 38, 24, 45, 32 },
    .hold_rise = 0.0f,
};
