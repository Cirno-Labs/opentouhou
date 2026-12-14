#include "th09/bullet_pool.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "stg/random.h"

#include <math.h>

// Komachi's part of the player (pl12): shots aimed at the orb target, the
// focus circle, and an extra attack that fires a spiral.

#define M_LEFT_OF_PLAY_AREA -144.0f

// Fires the shot on its frame at the orb target turned by the shot's
// angle, or straight up while the target is left of the play area.
static bool M_FireAimed(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (frame != shot->frame) {
        return false;
    }
    const VEC3 target = g_Players[side].orb_target;
    float angle = Player_GetAngleFrom(side, target) + shot->angle;
    if (target.x < M_LEFT_OF_PLAY_AREA) {
        angle = -MATH_HALF_PI;
    }
    Player_FireShot(side, bullet, shot);
    bullet->velocity.x = cosf(angle) * shot->speed;
    bullet->velocity.y = sinf(angle) * shot->speed;
    bullet->angle = angle;
    return true;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
    // The speed and angle of the next ring, and the angle's turn after it.
    float speed;
    float angle;
    float angle_step;
    int32_t count; // of the rings fired
} M_SPIRAL;

// Type 20: lands at random on the upper half of the other side.
static bool M_InitSpiral(EX_ATTACK *const attack)
{
    M_SPIRAL *const spiral = ExAttack_Alloc(attack, 1, sizeof(*spiral));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&spiral->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&spiral->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 8.0f;
    spiral->flight.landing.x = Random_F32SignedInRange(half_width);
    spiral->flight.landing.y = Random_F32InRange(144.0f) + 32.0f;
    ExAttack_AimFlight(attack, &spiral->flight);
    spiral->speed = 1.0f;
    spiral->angle = Random_F32SignedInRange(MATH_PI);
    spiral->angle_step = Random_U16InRange(2) ? 0.10471976f : -0.10471976f;
    return true;
}

// Flies in for 90 frames and hides, then every other frame for 30 frames
// fires a ring of 8 there, each faster and turned on, in three colors in
// turn.
static bool M_UpdateSpiral(EX_ATTACK *const attack)
{
    M_SPIRAL *const spiral = attack->data;
    if (spiral->state == 0) {
        if (ExAttack_Fly(attack, &spiral->flight, 90.0f)) {
            spiral->state = 1;
            attack->vms[0].visible = false;
        }
        return true;
    }
    if (attack->timer.current >= 30) {
        return false;
    }
    if (Timer_HasTicked(&attack->timer) && attack->timer.current % 2 == 0) {
        BULLET_SHOOTER shooter;
        BulletPool_ResetShooter(&shooter);
        shooter.pos = attack->pos;
        shooter.type = 0x15;
        shooter.aim = BULLET_AIM_RING_OFFSET;
        shooter.columns = 8;
        shooter.rows = 1;
        shooter.color = (int16_t)(spiral->count % 3);
        shooter.angle1 = spiral->angle;
        shooter.speed1 = spiral->speed;
        BulletPool_FirePattern(
            attack->target_side, BULLET_SET_SCRIPT, &shooter);
        spiral->count++;
        spiral->angle += spiral->angle_step;
        spiral->speed += 0.2f;
    }
    return true;
}

static const EX_ATTACK_TYPE m_Spiral = {
    M_InitSpiral,
    M_UpdateSpiral,
    nullptr,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = (40 - g_Session->rank.value) * 4;
    while (combo->extra_points >= cost) {
        ExAttack_Send(20, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterKomachi = {
    .sht_path = "pl12.sht",
    .ecl_path = "pl12.ecl",
    .hud_script = 12,
    .boss_script = 10,
    .anm_paths = { "pl12.anm", "pl12b.anm" },
    .focus_effect = 32,
    .effect_types = { 12, 10, 17, 41, 25 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Spiral },
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
    .shots = { .fire = { [7] = M_FireAimed } },
};
