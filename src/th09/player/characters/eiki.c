#include "th09/bullet_pool.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

// Eiki's part of the player (pl13): the focus circle, and an extra attack
// that doubles the other side's bullets.

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
    EX_ATTACK_DISC disc;
    float turn; // of the disc's texture
} M_MIRROR;

// Type 21: lands at random 128 to 256 down the other side as a disc.
static bool M_InitMirror(EX_ATTACK *const attack)
{
    M_MIRROR *const mirror = ExAttack_Alloc(attack, 1, sizeof(*mirror));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&mirror->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&mirror->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 24.0f;
    mirror->flight.landing.x = Random_F32SignedInRange(half_width);
    mirror->flight.landing.y = Random_F32InRange(128.0f) + 128.0f;
    ExAttack_AimFlight(attack, &mirror->flight);
    mirror->turn = -MATH_PI;
    ExAttack_InitDisc(&mirror->disc, mirror->flight.landing);
    return true;
}

// Flies in for 90 frames and lands hidden as the disc, its texture turning
// and its rim wobbling, doubling the bullets of the other side within 32.
// It ends once its sprite hides.
static bool M_UpdateMirror(EX_ATTACK *const attack)
{
    M_MIRROR *const mirror = attack->data;
    if (mirror->state == 0) {
        if (ExAttack_Fly(attack, &mirror->flight, 90.0f)) {
            mirror->state = 1;
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 11;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            attack->vms[0].visible = false;
        }
        return true;
    }
    float angle = mirror->turn;
    for (int32_t i = 1; i < 0x21; i++) {
        float u = 0.0f;
        float v = 0.0f;
        X87_SinCosScale(angle, 0.5f, &u, &v);
        mirror->disc.uvs[i] = (VEC2) { u + 0.5f, v + 0.5f };
        angle = Angle_AddNormalize(angle, 0.2026834f);
    }
    ExAttack_GrowDisc(&mirror->disc);
    mirror->turn = Angle_AddNormalize(mirror->turn, 0.05235988f);
    static const float speeds[BULLET_SET_COUNT] = { 1.0f, 0.7f };
    BulletPool_DoubleNear(
        attack->target_side, attack->pos, 32.0f, 0x16, speeds);
    return attack->vms[0].shown;
}

static void M_DrawMirror(EX_ATTACK *const attack, const ANM_DRAW *const draw)
{
    const M_MIRROR *const mirror = attack->data;
    if (mirror->state >= 1) {
        ExAttack_DrawDisc(attack, &mirror->disc, draw);
    }
}

static const EX_ATTACK_TYPE m_Mirror = {
    M_InitMirror,
    M_UpdateMirror,
    M_DrawMirror,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    while (combo->extra_points >= cost) {
        ExAttack_Send(21, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterEiki = {
    .sht_path = "pl13.sht",
    .ecl_path = "pl13.ecl",
    .hud_script = 14,
    .boss_script = 12,
    .anm_paths = { "pl13.anm", "pl13b.anm" },
    .focus_effect = 33,
    .effect_types = { 14, 12, 19, 44, 27 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Mirror },
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
};
