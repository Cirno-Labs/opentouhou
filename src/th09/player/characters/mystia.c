#include "th09/player/character.h"

// Mystia's part of the player (pl07).

const PLAYER_CHARACTER g_PlayerCharacterMystia = {
    .sht_path = "pl07.sht",
    .ecl_path = "pl07.ecl",
    .anm_paths = { "pl07.anm", "pl07b.anm" },
    .focus_effect = 25,
    .effect_types = { 12, 10, 17, 43, 25 },
    .hold_rise = 1.0f,
};
