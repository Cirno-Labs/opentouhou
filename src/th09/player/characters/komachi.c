#include "th09/player/character.h"

// Komachi's part of the player (pl12).

const PLAYER_CHARACTER g_PlayerCharacterKomachi = {
    .sht_path = "pl12.sht",
    .ecl_path = "pl12.ecl",
    .anm_paths = { "pl12.anm", "pl12b.anm" },
    .focus_effect = 32,
    .effect_types = { 12, 10, 17, 41, 25 },
    .hold_rise = 1.0f,
};
