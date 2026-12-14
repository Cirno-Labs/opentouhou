#include "th09/player/character.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

// Yuuka's part of the player (pl09): a focus circle with six petals
// around it.

#define M_PETAL_COUNT 6
#define M_PETAL_RADIUS 24.0f

// The petals' turns from the effect's angle, a sixth of a turn apart.
static const float m_PetalTurns[M_PETAL_COUNT] = {
    0.0f,    MATH_PI_RATIO(1, 3), MATH_PI_RATIO(2, 3),
    MATH_PI, MATH_PI_RATIO(4, 3), MATH_PI_RATIO(5, 3),
};

// Returns whether pos is within the focus effect's radius of the player
// or, no further out than 24 beyond it, within 24 of one of the petals
// there, the first at the effect's angle.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const EFFECT *const area = player->effects.focus_character;
    const float dx = player->pos.x - pos.x;
    const float dy = player->pos.y - pos.y;
    const float distance = dx * dx + dy * dy;
    if (distance < area->radius * area->radius) {
        return true;
    }
    const float reach = area->radius + M_PETAL_RADIUS;
    if (distance > reach * reach) {
        return false;
    }
    for (int32_t i = 0; i < M_PETAL_COUNT; i++) {
        const float angle = i == 0
            ? area->angle
            : Angle_AddNormalize(area->angle, m_PetalTurns[i]);
        VEC3 petal = {};
        X87_SinCosScale(angle, reach, &petal.x, &petal.y);
        const float px = petal.x + player->pos.x - pos.x;
        const float py = petal.y + player->pos.y - pos.y;
        if (px * px + py * py < M_PETAL_RADIUS * M_PETAL_RADIUS) {
            return true;
        }
    }
    return false;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = (30 - g_Session->rank.value) * 2;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 17 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterYuuka = {
    .sht_path = "pl09.sht",
    .ecl_path = "pl09.ecl",
    .anm_paths = { "pl09.anm", "pl09b.anm" },
    .focus_effect = 29,
    .effect_types = { 15, 13, 20, 42, 28 },
    .combo = M_SendCombo,
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
