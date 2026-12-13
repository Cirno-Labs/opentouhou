#include "th09/player/character.h"

#include "th09/session.h"

// The original's per-character tables at 0x4a1a10 to 0x4a1bd0: the focus
// effect, then the five effect types, in the player's order.
#define M_CHARACTER(name, number, focus, a, b, c, d, e)                        \
    [CHARACTER_##name] = {                                                     \
        .sht_path = "pl" number ".sht",                                        \
        .anm_paths = { "pl" number ".anm", "pl" number "b.anm" },              \
        .focus_effect = focus,                                                 \
        .effect_types = { a, b, c, d, e },                                     \
    }

const PLAYER_CHARACTER g_PlayerCharacters[16] = {
    M_CHARACTER(REIMU, "00", 10, 10, 29, 15, 42, 23),
    M_CHARACTER(MARISA, "01", 16, 10, 29, 15, 42, 23),
    M_CHARACTER(SAKUYA, "02", 17, 19, 38, 24, 45, 32),
    M_CHARACTER(YOUMU, "03", 18, 10, 31, 15, 45, 23),
    M_CHARACTER(REISEN, "04", 26, 10, 29, 15, 38, 23),
    M_CHARACTER(CIRNO, "05", 24, 10, 29, 15, 41, 23),
    M_CHARACTER(LYRICA, "06", 27, 9, 29, 14, 41, 22),
    M_CHARACTER(MYSTIA, "07", 25, 12, 10, 17, 43, 25),
    M_CHARACTER(TEWI, "08", 28, 15, 13, 20, 40, 28),
    M_CHARACTER(YUUKA, "09", 29, 15, 13, 20, 42, 28),
    M_CHARACTER(AYA, "10", 30, 13, 11, 18, 40, 26),
    M_CHARACTER(MEDICINE, "11", 31, 12, 10, 17, 40, 25),
    M_CHARACTER(KOMACHI, "12", 32, 12, 10, 17, 41, 25),
    M_CHARACTER(EIKI, "13", 33, 14, 12, 19, 44, 27),
    M_CHARACTER(MERLIN, "14", 36, 9, 29, 14, 34, 22),
    M_CHARACTER(LUNASA, "15", 37, 9, 29, 14, 41, 22),
};
