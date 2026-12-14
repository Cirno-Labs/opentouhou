#include "th09/bullet_pool.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "stg/random.h"

// Merlin's part of the player (pl14): a focus band that reaches across the
// play area, a combo that spends less than it needs, and an extra attack
// that fires curving bullets.

// Returns whether pos is within the focus effect's radius up or down.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const float dy = player->pos.y - pos.y;
    const float radius = player->effects.focus_character->radius;
    return dy * dy < radius * radius;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
} M_HORN;

// Type 25: lands at random on the top of the other side.
static bool M_InitHorn(EX_ATTACK *const attack)
{
    M_HORN *const horn = ExAttack_Alloc(attack, 1, sizeof(*horn));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&horn->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&horn->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 8.0f;
    horn->flight.landing.x = Random_F32SignedInRange(half_width);
    horn->flight.landing.y = Random_F32InRange(128.0f) + 32.0f;
    ExAttack_AimFlight(attack, &horn->flight);
    return true;
}

// Flies in for 90 frames, waits 20, then fires a bullet down that curves a
// little every 3 frames until it has been there 60 frames.
static bool M_UpdateHorn(EX_ATTACK *const attack)
{
    M_HORN *const horn = attack->data;
    if (horn->state == 0) {
        if (ExAttack_Fly(attack, &horn->flight, 90.0f)) {
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 8;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            horn->state = 1;
        }
        return true;
    }
    if (attack->timer.current <= 20) {
        return true;
    }
    if (Timer_HasTicked(&attack->timer) && attack->timer.current % 3 == 0) {
        BULLET_SHOOTER shooter;
        BulletPool_ResetShooter(&shooter);
        shooter.pos = attack->pos;
        shooter.pos.y += 24.0f;
        shooter.type = 0x13;
        shooter.aim = BULLET_AIM_RING;
        shooter.columns = 1;
        shooter.rows = 1;
        shooter.color = 1;
        shooter.angle1 = MATH_HALF_PI;
        shooter.speed1 = 1.2f;
        const BULLET_COMMAND curve = {
            .args = { 0.010833333f, Random_F32SignedInRange(0.015707964f) },
            .frames = 120,
            .flag = BULLET_FLAG_CURVE,
        };
        BulletPool_SetShooterCommand(&shooter, 0, curve);
        BulletPool_FirePattern(
            attack->target_side, BULLET_SET_ATTACK, &shooter);
    }
    return attack->timer.current <= 60;
}

static const EX_ATTACK_TYPE m_Horn = { M_InitHorn, M_UpdateHorn, nullptr };

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t rank = g_Session->rank.value;
    while (combo->extra_points >= 100 - rank * 3) {
        ExAttack_Send(25, side, pos);
        combo->extra_points -= (28 - rank) * 5;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterMerlin = {
    .sht_path = "pl14.sht",
    .ecl_path = "pl14.ecl",
    .hud_script = 9,
    .boss_script = 29,
    .anm_paths = { "pl14.anm", "pl14b.anm" },
    .focus_effect = 36,
    .effect_types = { 9, 29, 14, 34, 22 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Horn },
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
