#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "stg/random.h"
#include "stg/timer.h"

// Cirno's part of the player (pl05): the focus circle, her combo, and
// extra attacks that fall as icicles.

typedef struct {
    int32_t state;
    VEC3 velocity;
    VEC3 accel;
    EX_ATTACK_FLIGHT flight;
} M_ICICLE;

// Type 5, from the combo: lands at the top of the other side, near its
// player.
static bool M_InitIcicle(EX_ATTACK *const attack)
{
    M_ICICLE *const icicle = ExAttack_Alloc(attack, 1, sizeof(*icicle));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    icicle->accel.y = 0.028f;
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&icicle->flight);
    const float x = g_Players[attack->target_side].pos.x;
    icicle->flight.landing.x = Random_F32SignedInRange(32.0f) + x;
    icicle->flight.landing.y = 16.0f;
    ExAttack_AimFlight(attack, &icicle->flight);
    return true;
}

// Type 10, from an enemy: lands where it starts on its second frame, its
// timer past the flight, and falls drifting a little sideways.
static bool M_InitDroppedIcicle(EX_ATTACK *const attack)
{
    M_ICICLE *const icicle = ExAttack_Alloc(attack, 1, sizeof(*icicle));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    icicle->accel.x = Random_F32SignedInRange(0.001f);
    icicle->accel.y = 0.025f;
    Timer_Set(&attack->timer, 40);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&icicle->flight);
    icicle->flight.landing = (VEC3) { attack->pos.x, attack->pos.y, 0.0f };
    ExAttack_AimFlight(attack, &icicle->flight);
    return true;
}

// Flies in for 40 frames, waits 12, then falls as a 6 by 32 box, at up to
// 4.5, until it leaves the bottom or a clearing area takes it.
static bool M_UpdateIcicle(EX_ATTACK *const attack)
{
    M_ICICLE *const icicle = attack->data;
    const SIDE_ID target = attack->target_side;
    switch (icicle->state) {
    case 0:
        if (ExAttack_Fly(attack, &icicle->flight, 40.0f)) {
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 9;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            icicle->state = 1;
        }
        break;
    case 1:
        if (attack->timer.current <= 12) {
            break;
        }
        if (Player_CheckHitAreas(target, attack->pos, nullptr)
            == PLAYER_CONTACT_CLEARED) {
            icicle->state = 2;
            ExAttack_Break(attack);
            break;
        }
        attack->pos = Vec3_Add(attack->pos, icicle->velocity);
        icicle->velocity = Vec3_Add(icicle->velocity, icicle->accel);
        if (icicle->velocity.y > 4.5f) {
            icicle->velocity.y = 4.5f;
        }
        Player_AddThreat(
            target, attack->pos, (VEC3) { 6.0f, 32.0f, 0.0f }, nullptr);
        return attack->pos.y < 480.0f;
    default:
        return attack->timer.current <= 12;
    }
    return true;
}

static const EX_ATTACK_TYPE m_Icicle = {
    M_InitIcicle,
    M_UpdateIcicle,
    nullptr,
};

static const EX_ATTACK_TYPE m_DroppedIcicle = {
    M_InitDroppedIcicle,
    M_UpdateIcicle,
    nullptr,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = 25 - g_Session->rank.value / 2;
    while (combo->extra_points >= cost) {
        ExAttack_Send(5, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterCirno = {
    .sht_path = "pl05.sht",
    .ecl_path = "pl05.ecl",
    .hud_script = 10,
    .boss_script = 29,
    .anm_paths = { "pl05.anm", "pl05b.anm" },
    .focus_effect = 24,
    .effect_types = { 10, 29, 15, 41, 23 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Icicle, &m_DroppedIcicle },
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
};
