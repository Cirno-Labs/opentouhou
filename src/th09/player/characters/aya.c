#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <math.h>

// Aya's part of the player (pl10): shots that curl either way as they
// slow down, the focus arc, and extra attacks that dive at the player.

#define M_CURL 0.07853982f // pi / 40 a frame
#define M_SLOWING 0.96f

// Turns the bullet by turn and slows it down.
static void M_Curl(PLAYER_BULLET *const bullet, const float turn)
{
    const float angle = Angle_AddNormalize(bullet->angle, turn);
    const float speed = bullet->speed * M_SLOWING;
    bullet->angle = angle;
    bullet->speed = speed;
    bullet->velocity.x = cosf(angle) * speed;
    bullet->velocity.y = sinf(angle) * speed;
}

static bool M_CurlRight(
    [[maybe_unused]] const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    M_Curl(bullet, M_CURL);
    return false;
}

static bool M_CurlLeft(
    [[maybe_unused]] const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    M_Curl(bullet, -M_CURL);
    return false;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
    float heading;
    float speed;
    bool bounced; // off a side, which it does once
    // Where it was and its headings, newest first.
    VEC3 positions[16];
    float headings[16];
} M_GUST;

// Type 18, from the combo: lands at random on the top of the other side.
static bool M_InitGust(EX_ATTACK *const attack)
{
    M_GUST *const gust = ExAttack_Alloc(attack, 4, sizeof(*gust));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&gust->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&gust->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 8.0f;
    gust->flight.landing.x = Random_F32SignedInRange(half_width);
    gust->flight.landing.y = Random_F32InRange(128.0f);
    ExAttack_AimFlight(attack, &gust->flight);
    return true;
}

// Type 24, from an enemy: lands where it starts on its second frame, its
// timer past the flight.
static bool M_InitNearGust(EX_ATTACK *const attack)
{
    M_GUST *const gust = ExAttack_Alloc(attack, 4, sizeof(*gust));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&gust->velocity, 2.0f);
    Timer_Set(&attack->timer, 90);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&gust->flight);
    gust->flight.landing = (VEC3) { attack->pos.x, attack->pos.y, 0.0f };
    ExAttack_AimFlight(attack, &gust->flight);
    return true;
}

// Flies in for 90 frames, then heads for the other player, speeding up,
// three sprites trailing on its 2nd, 4th and 6th last positions. From
// frame 20 a circle of 12 ahead of it hits; it bounces off a side once,
// until it leaves the bottom or a clearing area takes it.
static bool M_UpdateGust(EX_ATTACK *const attack)
{
    M_GUST *const gust = attack->data;
    const SIDE_ID target = attack->target_side;
    const int32_t first = PLAYER_FIRST_SPRITE(attack->side);
    switch (gust->state) {
    case 0:
        if (!ExAttack_Fly(attack, &gust->flight, 90.0f)) {
            return true;
        }
        Anm_StartScriptAtOrigin(&attack->vms[0], first + 9);
        for (int32_t i = 1; i < 4; i++) {
            Anm_StartScriptAtOrigin(&attack->vms[i], first + 10);
        }
        gust->state = 1;
        gust->heading = Player_GetAngleTo(target, attack->pos);
        gust->speed = 0.2f;
        gust->bounced = false;
        for (int32_t i = 0; i < 16; i++) {
            gust->positions[i] = attack->pos;
            gust->headings[i] = attack->angle;
        }
        return true;
    case 1:
        break;
    default:
        return attack->timer.current <= 20;
    }
    for (int32_t i = 15; i > 0; i--) {
        gust->positions[i] = gust->positions[i - 1];
        gust->headings[i] = gust->headings[i - 1];
    }
    gust->positions[0] = attack->pos;
    gust->headings[0] = gust->heading;
    attack->vms[0].rotation.z = gust->heading;
    attack->vms[0].rotation_changed = true;
    for (int32_t i = 1; i < 4; i++) {
        ANM_VM *const vm = &attack->vms[i];
        const int32_t back = i * 2 - 1;
        vm->pos_offset = Vec3_Sub(gust->positions[back], attack->pos);
        vm->rotation.z = gust->headings[back];
        vm->rotation_changed = true;
    }
    if (attack->timer.current <= 20) {
        return true;
    }
    X87_SinCosScale(
        gust->heading, gust->speed, &gust->velocity.x, &gust->velocity.y);
    gust->speed += 0.1f;
    if (Player_CheckHitAreas(target, attack->pos, nullptr)
        == PLAYER_CONTACT_CLEARED) {
        gust->state = 2;
        ExAttack_Break(attack);
        return true;
    }
    attack->pos = Vec3_Add(attack->pos, gust->velocity);
    if (!gust->bounced && (attack->pos.x < -144.0f || attack->pos.x > 144.0f)) {
        gust->velocity.x = -gust->velocity.x;
        gust->heading = MATH_PI - gust->heading;
        gust->heading = Angle_AddNormalize(gust->heading, 0.0f);
        gust->bounced = true;
    }
    VEC3 ahead = attack->pos;
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(gust->heading, gust->speed, &x, &y);
    ahead.x += x;
    ahead.y += y;
    Player_AddThreatCircle(target, ahead, 12.0f);
    return attack->pos.y < 480.0f;
}

static const EX_ATTACK_TYPE m_Gust = { M_InitGust, M_UpdateGust, nullptr };

static const EX_ATTACK_TYPE m_NearGust = {
    M_InitNearGust,
    M_UpdateGust,
    nullptr,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = (25 - g_Session->rank.value) * 4;
    while (combo->extra_points >= cost) {
        ExAttack_Send(18, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterAya = {
    .sht_path = "pl10.sht",
    .ecl_path = "pl10.ecl",
    .hud_script = 13,
    .boss_script = 11,
    .anm_paths = { "pl10.anm", "pl10b.anm" },
    .focus_effect = 30,
    .effect_types = { 13, 11, 18, 40, 26 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Gust, &m_NearGust },
    .is_near = Player_IsInFocusArc,
    .hold_rise = 1.0f,
    .shots = { .update = { [6] = M_CurlRight, [7] = M_CurlLeft } },
};
