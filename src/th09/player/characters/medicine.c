#include "th09/player/character.h"
#include "th09/session.h"

#include "core/math/x87.h"
#include "stg/angle.h"

// Medicine's part of the player (pl11): a pentagram for the focus area.

#define M_POINT_TURN 1.2566371f // a fifth of a turn
#define M_GOLDEN 1.618f

// Returns whether p is left of the line from a to b, or on it. The cross
// product is summed in double, as the original sums it on the x87.
static bool M_IsLeftOf(const VEC3 p, const VEC3 a, const VEC3 b)
{
    const double py = p.y;
    const double ay = a.y;
    const double by = b.y;
    const double cross = (py - ay) * b.x + (ay - by) * p.x + (by - py) * a.x;
    return cross >= 0.0;
}

static bool M_IsInTriangle(
    const VEC3 p, const VEC3 a, const VEC3 b, const VEC3 c)
{
    return M_IsLeftOf(p, a, b) && M_IsLeftOf(p, b, c) && M_IsLeftOf(p, c, a);
}

// Returns the inner corner on the line from the point from to the point
// to, 1 / 1.618 of the way back from to.
static VEC3 M_InnerCorner(const VEC3 from, const VEC3 to)
{
    return Vec3_Add(Vec3_Scale(Vec3_Sub(from, to), 1.0f / M_GOLDEN), to);
}

// Returns whether pos is within the pentagram whose points lie the focus
// effect's radius from the player, the first at the effect's angle: in one
// of three triangles from a point to the far inner corners.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const EFFECT *const area = player->effects.focus_character;
    const VEC3 p = Vec3_Sub(pos, player->pos);
    VEC3 points[5] = {};
    float angle = area->angle;
    for (int32_t i = 0; i < 5; i++) {
        if (i > 0) {
            angle = Angle_AddNormalize(angle, M_POINT_TURN);
        }
        X87_SinCosScale(angle, area->radius, &points[i].x, &points[i].y);
    }
    const VEC3 inner_30 = M_InnerCorner(points[3], points[0]);
    const VEC3 inner_13 = M_InnerCorner(points[1], points[3]);
    const VEC3 inner_24 = M_InnerCorner(points[2], points[4]);
    return M_IsInTriangle(p, points[0], points[2], inner_30)
        || M_IsInTriangle(p, points[4], points[1], inner_24)
        || M_IsInTriangle(p, points[3], points[0], inner_13);
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 19 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterMedicine = {
    .sht_path = "pl11.sht",
    .ecl_path = "pl11.ecl",
    .anm_paths = { "pl11.anm", "pl11b.anm" },
    .focus_effect = 31,
    .effect_types = { 12, 10, 17, 40, 25 },
    .combo = M_SendCombo,
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
