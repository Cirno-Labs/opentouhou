#include "th09/bullet_pool.h"
#include "th09/player/character.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

// Mystia's part of the player (pl07): a focus circle above her, and a
// combo whose attacks cost spirit points too, and extra attacks that cross
// the play area firing rings.

// Returns whether pos is within the focus effect's radius of a point 1.5
// radii above the player.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const float radius = player->effects.focus_character->radius;
    const float dx = player->pos.x - pos.x;
    const float dy = player->pos.y - pos.y - radius * 1.5f;
    return dx * dx + dy * dy < radius * radius;
}

typedef struct {
    int32_t state;
    bool alternate; // flips after each bullet of types 11 and 12
    float heading;
    float spin; // where the rings start, turning a little each time
    float turn; // of the heading each frame, for type 6
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
} M_BIRD;

// Type 6, from the combo: lands on the left or right edge of the other
// side at a random height, heading across within 30 degrees and turning by
// up to 3/4 degree a frame.
static bool M_InitSwoop(EX_ATTACK *const attack)
{
    M_BIRD *const bird = ExAttack_Alloc(attack, 1, sizeof(*bird));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&bird->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&bird->flight);
    if (Random_U32InRange(2) != 0) {
        bird->flight.landing.x = -144.0f;
        bird->heading = Random_F32SignedInRange(MATH_PI_RATIO(1, 6));
    } else {
        bird->flight.landing.x = 144.0f;
        const float spread = Random_F32SignedInRange(MATH_PI_RATIO(1, 6));
        bird->heading = Angle_AddNormalize(MATH_PI, spread);
    }
    bird->turn = Random_F32SignedInRange(0.01308997f);
    bird->flight.landing.y = Random_F32InRange(320.0f);
    ExAttack_AimFlight(attack, &bird->flight);
    return true;
}

// Types 7 to 9 from an enemy: land on their second frame, their timer past
// the flight, on the left or right of the other side at y, heading across,
// at a random side for type 7, on the left for 9 and on the right for 8.
static void M_InitAcross(EX_ATTACK *const attack, const int32_t at, float y)
{
    M_BIRD *const bird = ExAttack_Alloc(attack, 1, sizeof(*bird));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    bird->heading = ExAttack_DrawVelocity(&bird->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    Timer_Set(&attack->timer, 90);
    ExAttack_DrawTangents(&bird->flight);
    const bool left = at < 0 || (at == 0 && Random_U32InRange(2) != 0);
    bird->flight.landing.x = left ? -144.0f : 144.0f;
    bird->heading = left ? 0.0f : MATH_PI;
    bird->flight.landing.y = y;
    ExAttack_AimFlight(attack, &bird->flight);
    bird->spin = Random_F32SignedInRange(MATH_PI);
}

static bool M_InitRings(EX_ATTACK *const attack)
{
    M_InitAcross(attack, 0, 224.0f);
    return true;
}

static bool M_InitRingsRight(EX_ATTACK *const attack)
{
    M_InitAcross(attack, 1, 192.0f);
    return true;
}

static bool M_InitRingsLeft(EX_ATTACK *const attack)
{
    M_InitAcross(attack, -1, 192.0f);
    return true;
}

// Types 11 and 12, from an enemy: land where they start on their second
// frame, their timer past the flight, heading at the send's heading.
static bool M_InitStream(EX_ATTACK *const attack)
{
    M_BIRD *const bird = ExAttack_Alloc(attack, 1, sizeof(*bird));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    Random_F32InRange(-MATH_PI); // the heading of the others, unused
    const float heading = attack->aim.heading;
    X87_SinCosScale(heading, 2.0f, &bird->velocity.x, &bird->velocity.y);
    bird->heading = heading;
    attack->layer = SIDE_SHARED;
    Timer_Set(&attack->timer, 90);
    ExAttack_DrawTangents(&bird->flight);
    bird->flight.landing = (VEC3) { attack->pos.x, attack->pos.y, 0.0f };
    ExAttack_AimFlight(attack, &bird->flight);
    bird->spin = Random_F32SignedInRange(MATH_PI);
    return true;
}

// Fires columns bullets of type in color, aimed by aim at angle: still for
// 80 frames, then speeding up for 120 by accel.
static void M_Fire(
    const EX_ATTACK *const attack, const int16_t type, const BULLET_AIM aim,
    const int16_t columns, const float angle, const float accel,
    const int16_t color)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = attack->pos;
    shooter.type = type;
    shooter.aim = aim;
    shooter.columns = columns;
    shooter.rows = 1;
    shooter.color = color;
    shooter.angle1 = angle;
    const BULLET_COMMAND wait = { .frames = 80, .flag = BULLET_FLAG_WAIT };
    const BULLET_COMMAND speed_up = {
        .args = { accel, -999.0f },
        .frames = 120,
        .flag = BULLET_FLAG_ACCELERATE,
    };
    BulletPool_SetShooterCommand(&shooter, 0, wait);
    BulletPool_SetShooterCommand(&shooter, 1, speed_up);
    shooter.flags =
        BULLET_FLAG_WAIT | BULLET_FLAG_ACCELERATE | BULLET_FLAG_SPAWN_2;
    BulletPool_FirePattern(attack->target_side, BULLET_SET_ATTACK, &shooter);
}

static bool M_Ticks(const TIMER *const timer, const int32_t every)
{
    return Timer_HasTicked(timer) && timer->current % every == 0;
}

// Type 6 fires two bullets along its heading every 20 - rank / 8 frames.
static void M_FireSwoop(EX_ATTACK *const attack, M_BIRD *const bird)
{
    const int32_t rank = g_Session->rank.value;
    if (M_Ticks(&attack->timer, 20 - rank / 8)) {
        const float accel = (float)rank * 0.00037878787f + 0.015833333f;
        const BULLET_AIM aim = BULLET_AIM_RING_OFFSET;
        M_Fire(attack, 6, aim, 2, bird->heading, accel, 6);
    }
}

// Types 7 to 9 fire a turning ring by the sender's shot level every
// 10 - difficulty frames; type 7 a second too, of type 0, mirrored.
static void M_FireRing(
    EX_ATTACK *const attack, M_BIRD *const bird, const bool mirrored)
{
    if (!M_Ticks(&attack->timer, 10 - g_Session->run.difficulty)) {
        return;
    }
    const int32_t level = g_Players[attack->side].state.level;
    bird->spin = Angle_AddNormalize(bird->spin, 0.10471976f);
    const int16_t columns = (int16_t)(level / 5 + 2);
    const float accel = ((float)level * 0.1f + 2.0f) * 0.008333334f;
    const BULLET_AIM aim = BULLET_AIM_RING_OFFSET;
    M_Fire(attack, 6, aim, columns, bird->spin, accel, 2);
    if (mirrored) {
        const float angle = Angle_AddNormalize(MATH_PI, -bird->spin);
        M_Fire(attack, 0, BULLET_AIM_RING, columns, angle, accel, 2);
    }
}

static void M_FireRings(EX_ATTACK *const attack, M_BIRD *const bird)
{
    M_FireRing(attack, bird, true);
}

static void M_FireOneRing(EX_ATTACK *const attack, M_BIRD *const bird)
{
    M_FireRing(attack, bird, false);
}

// Types 11 and 12 fire one bullet every 10 frames, of types 0 and 6 in
// turn, by the sender's base shot level: 11 along the spin, 12 along the
// heading while the spin turns.
static void M_FireStream(
    EX_ATTACK *const attack, M_BIRD *const bird, const bool along_spin)
{
    if (!M_Ticks(&attack->timer, 10)) {
        return;
    }
    const int32_t level = g_Players[attack->side].state.base_level;
    bird->spin = Angle_AddNormalize(bird->spin, 0.10471976f);
    const float angle = along_spin ? bird->spin : bird->heading;
    const float accel = ((float)level * 0.05f + 2.0f) * 0.008333334f;
    const int16_t type = bird->alternate ? 6 : 0;
    M_Fire(attack, type, BULLET_AIM_RING_OFFSET, 1, angle, accel, 2);
    bird->alternate = !bird->alternate;
}

static void M_FireSpinStream(EX_ATTACK *const attack, M_BIRD *const bird)
{
    M_FireStream(attack, bird, true);
}

static void M_FireHeadingStream(EX_ATTACK *const attack, M_BIRD *const bird)
{
    M_FireStream(attack, bird, false);
}

// Flies in for 90 frames, waits 20, then crosses the side at its heading
// at 1.5, firing, until it leaves the side or a clearing area takes it.
// Type 6 turns its heading as it goes.
static bool M_UpdateBird(
    EX_ATTACK *const attack, void (*fire)(EX_ATTACK *, M_BIRD *),
    const bool turns)
{
    M_BIRD *const bird = attack->data;
    switch (bird->state) {
    case 0:
        if (ExAttack_Fly(attack, &bird->flight, 90.0f)) {
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 9;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            bird->state = 1;
        }
        return true;
    case 1:
        if (attack->timer.current > 20) {
            fire(attack, bird);
            const VEC3 pos = attack->pos;
            if (Player_CheckHitAreas(attack->target_side, pos, nullptr)
                == PLAYER_CONTACT_CLEARED) {
                bird->state = 2;
                ExAttack_Break(attack);
            } else {
                X87_SinCosScale(
                    bird->heading, 1.5f, &bird->velocity.x, &bird->velocity.y);
                if (turns) {
                    bird->heading =
                        Angle_AddNormalize(bird->heading, bird->turn);
                }
                attack->pos = Vec3_Add(attack->pos, bird->velocity);
                if (attack->pos.y >= 480.0f || attack->pos.y <= -32.0f
                    || attack->pos.x >= 176.0f || attack->pos.x <= -176.0f) {
                    return false;
                }
            }
        }
        attack->angle = bird->heading;
        return true;
    default:
        return attack->timer.current <= 20;
    }
}

static bool M_UpdateSwoop(EX_ATTACK *const attack)
{
    return M_UpdateBird(attack, M_FireSwoop, true);
}

static bool M_UpdateRings(EX_ATTACK *const attack)
{
    return M_UpdateBird(attack, M_FireRings, false);
}

static bool M_UpdateRing(EX_ATTACK *const attack)
{
    return M_UpdateBird(attack, M_FireOneRing, false);
}

static bool M_UpdateSpinStream(EX_ATTACK *const attack)
{
    return M_UpdateBird(attack, M_FireSpinStream, false);
}

static bool M_UpdateHeadingStream(EX_ATTACK *const attack)
{
    return M_UpdateBird(attack, M_FireHeadingStream, false);
}

static const EX_ATTACK_TYPE m_Swoop = { M_InitSwoop, M_UpdateSwoop, nullptr };

static const EX_ATTACK_TYPE m_Rings = { M_InitRings, M_UpdateRings, nullptr };

static const EX_ATTACK_TYPE m_RingsRight = {
    M_InitRingsRight,
    M_UpdateRing,
    nullptr,
};

static const EX_ATTACK_TYPE m_RingsLeft = {
    M_InitRingsLeft,
    M_UpdateRing,
    nullptr,
};

static const EX_ATTACK_TYPE m_SpinStream = {
    M_InitStream,
    M_UpdateSpinStream,
    nullptr,
};

static const EX_ATTACK_TYPE m_HeadingStream = {
    M_InitStream,
    M_UpdateHeadingStream,
    nullptr,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = 200 - g_Session->rank.value * 3;
    while (combo->extra_points >= cost) {
        ExAttack_Send(6, side, pos);
        combo->extra_points -= cost;
        combo->spirit_points -= 5;
        if (combo->spirit_points < 0) {
            combo->spirit_points = 0;
        }
    }
}

const PLAYER_CHARACTER g_PlayerCharacterMystia = {
    .sht_path = "pl07.sht",
    .ecl_path = "pl07.ecl",
    .hud_script = 12,
    .boss_script = 10,
    .anm_paths = { "pl07.anm", "pl07b.anm" },
    .focus_effect = 25,
    .effect_types = { 12, 10, 17, 43, 25 },
    .combo = M_SendCombo,
    .ex_attacks = {
        &m_Swoop,
        &m_Rings,
        &m_RingsRight,
        &m_RingsLeft,
        &m_SpinStream,
        &m_HeadingStream,
    },
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
