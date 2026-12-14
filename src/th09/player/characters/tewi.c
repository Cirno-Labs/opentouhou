#include "th09/player/character.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

// Tewi's part of the player (pl08): a focus circle beside the player.

// Returns whether pos is within the focus effect's radius of a point
// sqrt(3) / 2 radii from the player, at a right angle to the effect's
// angle, on the side away from pos.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const EFFECT *const area = player->effects.focus_character;
    const float angle = Angle_AddNormalize(area->angle, MATH_HALF_PI);
    VEC3 offset = {};
    X87_SinCosScale(angle, area->radius * 0.8660254f, &offset.x, &offset.y);
    const float dx = pos.x - player->pos.x;
    const float dy = pos.y - player->pos.y;
    const VEC3 center = dx * offset.x + dy * offset.y > 0.0f
        ? Vec3_Sub(player->pos, offset)
        : Vec3_Add(player->pos, offset);
    const float cx = center.x - pos.x;
    const float cy = center.y - pos.y;
    return cx * cx + cy * cy < area->radius * area->radius;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = 100 - g_Session->rank.value * 3;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 16 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterTewi = {
    .sht_path = "pl08.sht",
    .ecl_path = "pl08.ecl",
    .anm_paths = { "pl08.anm", "pl08b.anm" },
    .focus_effect = 28,
    .effect_types = { 15, 13, 20, 40, 28 },
    .combo = M_SendCombo,
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
