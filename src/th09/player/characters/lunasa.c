#include "th09/bullet_pool.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "stg/random.h"

// Lunasa's part of the player (pl15): a focus cross of two bands, up and
// down and across the play area, and an extra attack that fires at the
// player.

// Returns whether pos is within the focus effect's radius across or up or
// down.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const float dx = player->pos.x - pos.x;
    const float dy = player->pos.y - pos.y;
    const float radius = player->effects.focus_character->radius;
    return dx * dx < radius * radius || dy * dy < radius * radius;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
} M_VIOLIN;

// Type 26: lands at random on the lower half of the other side.
static bool M_InitViolin(EX_ATTACK *const attack)
{
    M_VIOLIN *const violin = ExAttack_Alloc(attack, 1, sizeof(*violin));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&violin->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&violin->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 8.0f;
    violin->flight.landing.x = Random_F32SignedInRange(half_width);
    violin->flight.landing.y = Random_F32InRange(128.0f) + 200.0f;
    ExAttack_AimFlight(attack, &violin->flight);
    return true;
}

// Flies in for 90 frames, waits 20, then fires a speeding ring of one at
// the player every 3 frames until it has been there 50 frames.
static bool M_UpdateViolin(EX_ATTACK *const attack)
{
    M_VIOLIN *const violin = attack->data;
    if (violin->state == 0) {
        if (ExAttack_Fly(attack, &violin->flight, 90.0f)) {
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 8;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            violin->state = 1;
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
        shooter.type = 0x13;
        shooter.aim = BULLET_AIM_RING_AT_PLAYER;
        shooter.columns = 1;
        shooter.rows = 1;
        shooter.color = 2;
        shooter.angle1 = 0.0f;
        shooter.speed1 = 0.2f;
        const BULLET_COMMAND accelerate = {
            .args = { 0.006666667f, -999.0f },
            .frames = 120,
            .flag = BULLET_FLAG_ACCELERATE,
        };
        BulletPool_SetShooterCommand(&shooter, 0, accelerate);
        BulletPool_FirePattern(
            attack->target_side, BULLET_SET_ATTACK, &shooter);
    }
    return attack->timer.current <= 50;
}

static const EX_ATTACK_TYPE m_Violin = {
    M_InitViolin,
    M_UpdateViolin,
    nullptr,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = 80 - g_Session->rank.value * 3;
    while (combo->extra_points >= cost) {
        ExAttack_Send(26, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterLunasa = {
    .sht_path = "pl15.sht",
    .ecl_path = "pl15.ecl",
    .hud_script = 9,
    .boss_script = 29,
    .anm_paths = { "pl15.anm", "pl15b.anm" },
    .focus_effect = 37,
    .effect_types = { 9, 29, 14, 41, 22 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Violin },
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
