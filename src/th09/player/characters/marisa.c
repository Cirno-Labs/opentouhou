#include "th09/player/character.h"
#include "th09/session.h"

// Marisa's part of the player (pl01): a focus area that opens upwards.

// Returns whether pos is above the player, within a parabola about it that
// the focus effect's spread widens, and at least 14 across.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    float top = player->pos.y + 32.0f;
    if (top <= pos.y) {
        return false;
    }
    top = pos.y - (top - 448.0f);
    const float dx = pos.x - player->pos.x;
    const float spread = player->effects.focus_character->spread;
    float width = (200704.0f - top * top) * spread * spread;
    if (width < 196.0f) {
        width = 196.0f;
    }
    return dx * dx <= width;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t rank = g_Session->rank.value;
    while (combo->extra_points >= (40 - rank) * 3) {
        // ex_attack: send extra attack 2 from pos to the other side.
        combo->extra_points -= (30 - rank) * 4;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterMarisa = {
    .sht_path = "pl01.sht",
    .ecl_path = "pl01.ecl",
    .anm_paths = { "pl01.anm", "pl01b.anm" },
    .focus_effect = 16,
    .effect_types = { 10, 29, 15, 42, 23 },
    .combo = M_SendCombo,
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
