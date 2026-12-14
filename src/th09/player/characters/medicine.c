#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

// Medicine's part of the player (pl11): a pentagram for the focus area,
// and an extra attack that slows the other player.

#define M_POINT_TURN MATH_PI_RATIO(2, 5) // a fifth of a turn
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

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
    EX_ATTACK_DISC disc;
    // How fast its texture scrolls; the original scrolls both ways by
    // scroll_u.
    float scroll_u;
    float scroll_v;
} M_POISON;

// Type 19: lands at random on the lower part of the other side as a disc.
static bool M_InitPoison(EX_ATTACK *const attack)
{
    M_POISON *const poison = ExAttack_Alloc(attack, 1, sizeof(*poison));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&poison->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&poison->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 24.0f;
    poison->flight.landing.x = Random_F32SignedInRange(half_width);
    poison->flight.landing.y = 448.0f - Random_F32InRange(256.0f);
    ExAttack_AimFlight(attack, &poison->flight);
    ExAttack_InitDisc(&poison->disc, poison->flight.landing);
    poison->scroll_u = Random_F32SignedInRange(0.008333334f);
    poison->scroll_v = Random_F32SignedInRange(0.008333334f);
    return true;
}

// Scrolls each texture coordinate of disc by scroll, and every one of them
// by a whole texture when one falls below 0.
static void M_Scroll(EX_ATTACK_DISC *const disc, const float scroll)
{
    for (int32_t i = 0; i < 0x21; i++) {
        disc->uvs[i].x += scroll;
        if (disc->uvs[i].x < 0.0f) {
            for (int32_t j = 0; j < 0x21; j++) {
                disc->uvs[j].x += 1.0f;
            }
        }
        disc->uvs[i].y += scroll;
        if (disc->uvs[i].y < 0.0f) {
            for (int32_t j = 0; j < 0x21; j++) {
                disc->uvs[j].y += 1.0f;
            }
        }
    }
}

// Flies in for 90 frames and lands hidden as the disc, its texture
// scrolling and its rim wobbling. From frame 20 to 300 it slows the other
// player to 0.4 within 64. It ends once its sprite hides.
static bool M_UpdatePoison(EX_ATTACK *const attack)
{
    M_POISON *const poison = attack->data;
    if (poison->state == 0) {
        if (ExAttack_Fly(attack, &poison->flight, 90.0f)) {
            poison->state = 1;
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 9;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            attack->vms[0].visible = false;
        }
        return true;
    }
    M_Scroll(&poison->disc, poison->scroll_u);
    ExAttack_GrowDisc(&poison->disc);
    const int32_t frame = attack->timer.current;
    if (frame < 300 && frame > 20) {
        const SIDE_ID target = attack->target_side;
        const VEC3 diff = Vec3_Sub(g_Players[target].pos, attack->pos);
        if (diff.x * diff.x + diff.y * diff.y <= 4096.0f) {
            Player_SlowFrame(target, 0.4f);
        }
    }
    return attack->vms[0].shown;
}

static void M_DrawPoison(EX_ATTACK *const attack, const ANM_DRAW *const draw)
{
    const M_POISON *const poison = attack->data;
    if (poison->state >= 1) {
        ExAttack_DrawDisc(attack, &poison->disc, draw);
    }
}

static const EX_ATTACK_TYPE m_Poison = {
    M_InitPoison,
    M_UpdatePoison,
    M_DrawPoison,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    while (combo->extra_points >= cost) {
        ExAttack_Send(19, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterMedicine = {
    .sht_path = "pl11.sht",
    .ecl_path = "pl11.ecl",
    .hud_script = 12,
    .boss_script = 10,
    .anm_paths = { "pl11.anm", "pl11b.anm" },
    .focus_effect = 31,
    .effect_types = { 12, 10, 17, 40, 25 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Poison },
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
