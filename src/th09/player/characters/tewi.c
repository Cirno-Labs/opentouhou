#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

// Tewi's part of the player (pl08): a focus circle beside the player, and
// extra attacks that drift down.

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

typedef struct {
    int32_t state;
    VEC3 velocity;
    float drift; // added to the velocity's x each frame
    EX_ATTACK_FLIGHT flight;
} M_HOP;

// Type 16, from the combo: lands at random on the top of the other side,
// away from its edges.
static bool M_InitHop(EX_ATTACK *const attack)
{
    M_HOP *const hop = ExAttack_Alloc(attack, 1, sizeof(*hop));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&hop->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&hop->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 64.0f;
    hop->flight.landing.x = Random_F32SignedInRange(half_width);
    hop->flight.landing.y = Random_F32InRange(128.0f);
    ExAttack_AimFlight(attack, &hop->flight);
    return true;
}

// Type 23, from an enemy: lands where it starts on its second frame, its
// timer past the flight.
static bool M_InitNearHop(EX_ATTACK *const attack)
{
    M_HOP *const hop = ExAttack_Alloc(attack, 1, sizeof(*hop));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    Timer_Set(&attack->timer, 90);
    ExAttack_DrawVelocity(&hop->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&hop->flight);
    hop->flight.landing = (VEC3) { attack->pos.x, attack->pos.y, 0.0f };
    ExAttack_AimFlight(attack, &hop->flight);
    return true;
}

// Flies in for 90 frames, waits 20, then falls drifting away from the
// middle and back off the edges as a circle of 13, until it reaches the
// bottom or a clearing area takes it.
static bool M_UpdateHop(EX_ATTACK *const attack)
{
    M_HOP *const hop = attack->data;
    const SIDE_ID target = attack->target_side;
    switch (hop->state) {
    case 0:
        if (ExAttack_Fly(attack, &hop->flight, 90.0f)) {
            hop->state = 1;
            const bool left = attack->pos.x < 0.0f;
            const int32_t first = PLAYER_FIRST_SPRITE(attack->side);
            Anm_StartScriptAtOrigin(&attack->vms[0], first + (left ? 11 : 12));
            hop->drift = left ? -0.03f : 0.03f;
            hop->velocity.y = 2.0f;
            hop->velocity.x = 0.0f;
        }
        break;
    case 1:
        if (attack->timer.current <= 20) {
            break;
        }
        if (Player_CheckHitAreas(target, attack->pos, nullptr)
            == PLAYER_CONTACT_CLEARED) {
            hop->state = 2;
            ExAttack_Break(attack);
            break;
        }
        attack->pos = Vec3_Add(attack->pos, hop->velocity);
        hop->velocity.x += hop->drift;
        if (attack->pos.x < -144.0f || attack->pos.x > 144.0f) {
            hop->velocity.x *= -1.0f;
        }
        if (attack->pos.y >= 464.0f) {
            return false;
        }
        Player_AddThreatCircle(target, attack->pos, 13.0f);
        break;
    default:
        return attack->timer.current <= 20;
    }
    return true;
}

static const EX_ATTACK_TYPE m_Hop = { M_InitHop, M_UpdateHop, nullptr };

static const EX_ATTACK_TYPE m_NearHop = { M_InitNearHop, M_UpdateHop, nullptr };

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = 100 - g_Session->rank.value * 3;
    while (combo->extra_points >= cost) {
        ExAttack_Send(16, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterTewi = {
    .sht_path = "pl08.sht",
    .ecl_path = "pl08.ecl",
    .hud_script = 15,
    .boss_script = 13,
    .anm_paths = { "pl08.anm", "pl08b.anm" },
    .focus_effect = 28,
    .effect_types = { 15, 13, 20, 40, 28 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Hop, &m_NearHop },
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
