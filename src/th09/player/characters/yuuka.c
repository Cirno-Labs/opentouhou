#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

#define M_PETAL_COUNT 6
#define M_PETAL_RADIUS 24.0f

static const float m_PetalTurns[M_PETAL_COUNT] = {
    0.0f,    MATH_PI_RATIO(1, 3), MATH_PI_RATIO(2, 3),
    MATH_PI, MATH_PI_RATIO(4, 3), MATH_PI_RATIO(5, 3),
};

static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const EFFECT *const area = player->effects.focus_character;
    const float dx = player->pos.x - pos.x;
    const float dy = player->pos.y - pos.y;
    const float distance = dx * dx + dy * dy;
    if (distance < area->radius * area->radius) {
        return true;
    }
    const float reach = area->radius + M_PETAL_RADIUS;
    if (distance > reach * reach) {
        return false;
    }
    for (int32_t i = 0; i < M_PETAL_COUNT; i++) {
        const float angle = i == 0
            ? area->angle
            : Angle_AddNormalize(area->angle, m_PetalTurns[i]);
        VEC3 petal = {};
        X87_SinCosScale(angle, reach, &petal.x, &petal.y);
        const float px = petal.x + player->pos.x - pos.x;
        const float py = petal.y + player->pos.y - pos.y;
        if (px * px + py * py < M_PETAL_RADIUS * M_PETAL_RADIUS) {
            return true;
        }
    }
    return false;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
    int32_t variant; // of the four sprites, picked as it lands
} M_FLOWER;

static bool M_InitFlower(EX_ATTACK *const attack)
{
    M_FLOWER *const flower = ExAttack_Alloc(attack, 1, sizeof(*flower));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    Random_F32InRange(-MATH_PI); // the heading of the others, unused
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&flower->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 8.0f;
    flower->flight.landing.x = Random_F32SignedInRange(half_width);
    flower->flight.landing.y = Random_F32InRange(128.0f);
    ExAttack_AimFlight(attack, &flower->flight);
    flower->velocity.y = Random_F32InRange(2.0f) + 0.5f;
    return true;
}

static bool M_UpdateFlower(EX_ATTACK *const attack)
{
    M_FLOWER *const flower = attack->data;
    const SIDE_ID target = attack->target_side;
    switch (flower->state) {
    case 0:
        if (ExAttack_Fly(attack, &flower->flight, 90.0f)) {
            flower->variant = Random_U16InRange(4);
            const int32_t first = PLAYER_FIRST_SPRITE(attack->side);
            Anm_StartScriptAtOrigin(
                &attack->vms[0], first + flower->variant + 9);
            flower->state = 1;
        }
        break;
    case 1:
        if (attack->timer.current <= 20) {
            break;
        }
        if (Player_CheckHitAreas(target, attack->pos, nullptr)
            == PLAYER_CONTACT_CLEARED) {
            flower->state = 2;
            ExAttack_Break(attack);
            break;
        }
        attack->pos = Vec3_Add(attack->pos, flower->velocity);
        Player_AddThreatCircle(
            target, attack->pos, flower->variant < 2 ? 28.0f : 18.0f);
        return attack->pos.y < 512.0f;
    default:
        return attack->timer.current <= 20;
    }
    return true;
}

static const EX_ATTACK_TYPE m_Flower = {
    M_InitFlower,
    M_UpdateFlower,
    nullptr,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = (30 - g_Session->rank.value) * 2;
    while (combo->extra_points >= cost) {
        ExAttack_Send(17, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterYuuka = {
    .sht_path = "pl09.sht",
    .ecl_path = "pl09.ecl",
    .hud_script = 15,
    .boss_script = 13,
    .anm_paths = { "pl09.anm", "pl09b.anm" },
    .focus_effect = 29,
    .effect_types = { 15, 13, 20, 42, 28 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Flower },
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};
