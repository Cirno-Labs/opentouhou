#include "th09/bullet_pool.h"
#include "th09/effect_pool.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/color.h"
#include "core/math/common.h"
#include "stg/random.h"

// Lyrica's part of the player (pl06): shots fired from the effect in the
// side's reserved slot 5 or while it does not run, a focus band that
// reaches up and down the play area, and an extra attack that bursts into
// bullets.

#define M_EFFECT_SLOT 5

// Starts the effect that the other shots fire from. It fires no bullet.
static bool M_FireEffect(
    const SIDE_ID side, [[maybe_unused]] PLAYER_BULLET *const bullet,
    const int32_t frame, const SHOT *const shot)
{
    if (frame == shot->frame) {
        EffectPool_SpawnReserved(
            side, EFFECT_SHOT_SOURCE, g_Players[side].pos, M_EFFECT_SLOT,
            COLOR_WHITE);
    }
    return false;
}

// Fires the shot on its frame while the effect does not run.
static bool M_FireUnlessEffect(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (EffectPool_GetReserved(side, M_EFFECT_SLOT)->active
        || frame != shot->frame) {
        return false;
    }
    Player_FireShot(side, bullet, shot);
    return true;
}

// Fires the shot on its frame from the effect, straight up at its speed.
static bool M_FireFromEffect(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (frame != shot->frame) {
        return false;
    }
    Player_FireShot(side, bullet, shot);
    bullet->pos = EffectPool_GetReserved(side, M_EFFECT_SLOT)->pos;
    bullet->angle = -MATH_HALF_PI;
    bullet->velocity.x = 0.0f;
    bullet->velocity.y = -shot->speed;
    return true;
}

// Returns whether pos is within the focus effect's radius across.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const float dx = player->pos.x - pos.x;
    const float radius = player->effects.focus_character->radius;
    return dx * dx < radius * radius;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
} M_BURST;

// Type 15: lands at random on the middle of the other side.
static bool M_InitBurst(EX_ATTACK *const attack)
{
    M_BURST *const burst = ExAttack_Alloc(attack, 1, sizeof(*burst));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&burst->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&burst->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 8.0f;
    burst->flight.landing.x = Random_F32SignedInRange(half_width);
    burst->flight.landing.y = Random_F32InRange(200.0f) + 128.0f;
    ExAttack_AimFlight(attack, &burst->flight);
    return true;
}

// Flies in for 90 frames, then after 20 fires a ring of 8 speeding bullets
// at a random angle, and again offset in color 4, and ends.
static bool M_UpdateBurst(EX_ATTACK *const attack)
{
    M_BURST *const burst = attack->data;
    if (burst->state == 0) {
        if (ExAttack_Fly(attack, &burst->flight, 90.0f)) {
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 8;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            burst->state = 1;
        }
        return true;
    }
    if (attack->timer.current <= 20) {
        return true;
    }
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = attack->pos;
    shooter.type = 0x13;
    shooter.aim = BULLET_AIM_RING_OFFSET;
    shooter.columns = 8;
    shooter.rows = 1;
    shooter.angle1 = Random_F32SignedInRange(MATH_PI);
    shooter.speed1 = 0.2f;
    const BULLET_COMMAND first = {
        .args = { 0.016666668f, -999.0f },
        .frames = 120,
        .flag = BULLET_FLAG_ACCELERATE,
    };
    BulletPool_SetShooterCommand(&shooter, 0, first);
    BulletPool_FirePattern(attack->target_side, BULLET_SET_ATTACK, &shooter);
    shooter.aim = BULLET_AIM_RING;
    shooter.color = 4;
    const BULLET_COMMAND second = {
        .args = { 0.016f, -999.0f },
        .frames = 100,
        .flag = BULLET_FLAG_ACCELERATE,
    };
    BulletPool_SetShooterCommand(&shooter, 0, second);
    BulletPool_FirePattern(attack->target_side, BULLET_SET_ATTACK, &shooter);
    return false;
}

static const EX_ATTACK_TYPE m_Burst = { M_InitBurst, M_UpdateBurst, nullptr };

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t rank = g_Session->rank.value;
    while (combo->extra_points >= 100 - rank * 3) {
        ExAttack_Send(15, side, pos);
        combo->extra_points -= (28 - rank) * 5;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterLyrica = {
    .sht_path = "pl06.sht",
    .ecl_path = "pl06.ecl",
    .hud_script = 9,
    .boss_script = 29,
    .anm_paths = { "pl06.anm", "pl06b.anm" },
    .focus_effect = 27,
    .effect_types = { 9, 29, 14, 41, 22 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Burst },
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
    .shots = {
        .fire = {
            [4] = M_FireEffect,
            [5] = M_FireUnlessEffect,
            [6] = M_FireFromEffect,
        },
    },
};
