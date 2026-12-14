#include "th09/player/character.h"

// Tewi's part of the player (pl08).

const PLAYER_CHARACTER g_PlayerCharacterTewi = {
    .sht_path = "pl08.sht",
    .ecl_path = "pl08.ecl",
    .anm_paths = { "pl08.anm", "pl08b.anm" },
    .focus_effect = 28,
    .effect_types = { 15, 13, 20, 40, 28 },
    .hold_rise = 1.0f,
};
