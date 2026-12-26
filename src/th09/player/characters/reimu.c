#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/x87.h"
#include "stg/random.h"
#include "stg/timer.h"

#define M_HOMING_FROM 40
#define M_NO_TARGET -900.0f
#define M_MAX_SPEED 10.0f

static bool M_UpdateOrb(const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    const VEC3 target = g_Players[side].orb_target;
    if (bullet->state == PLAYER_BULLET_FLYING
        && bullet->timer.current >= M_HOMING_FROM
        && Timer_HasTicked(&bullet->timer)) {
        float x = 0.0f;
        float y = 0.0f;
        float len = 0.0f;
        if (target.x > M_NO_TARGET) {
            x = target.x - bullet->pos.x;
            y = target.y - bullet->pos.y;
            len = X87_Sqrt(x * x + y * y) / (bullet->speed * 0.25f);
            if (len < 1.0f) {
                len = 1.0f;
            }
            x = x / len + bullet->velocity.x;
            y = y / len + bullet->velocity.y;
            len = X87_Sqrt(x * x + y * y);
            bullet->speed = len > M_MAX_SPEED ? M_MAX_SPEED : len;
            if (bullet->speed < 1.0f) {
                bullet->speed = 1.0f;
            }
            bullet->velocity.x = x * bullet->speed / len;
            bullet->velocity.y = y * bullet->speed / len;
        } else if (bullet->speed < M_MAX_SPEED) {
            bullet->speed += 0.33333334f;
            x = bullet->velocity.x;
            y = bullet->velocity.y;
            len = X87_Sqrt(x * x + y * y);
            bullet->velocity.x = x * bullet->speed / len;
            bullet->velocity.y = y * bullet->speed / len;
        }
    }
    bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
    return false;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
} M_DROP;

static bool M_InitDrop(EX_ATTACK *const attack)
{
    M_DROP *const drop = ExAttack_Alloc(attack, 1, sizeof(*drop));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&drop->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&drop->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 8.0f;
    drop->flight.landing.x = Random_F32SignedInRange(half_width);
    drop->flight.landing.y = Random_F32InRange(128.0f);
    ExAttack_AimFlight(attack, &drop->flight);
    return true;
}

static bool M_InitNearDrop(EX_ATTACK *const attack)
{
    M_DROP *const drop = ExAttack_Alloc(attack, 1, sizeof(*drop));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&drop->velocity, 2.0f);
    Timer_Set(&attack->timer, 90);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&drop->flight);
    drop->flight.landing.x = Random_F32SignedInRange(64.0f) + attack->pos.x;
    drop->flight.landing.y = Random_F32SignedInRange(64.0f) + attack->pos.x;
    const SIDE_ID camera = g_Playfield->camera;
    drop->flight.start = Playfield_ToScreen(camera, attack->pos);
    drop->flight.start.z = 0.0f;
    drop->flight.end = Playfield_ToScreen(camera, drop->flight.landing);
    drop->flight.end.z = 0.0f;
    return true;
}

static bool M_UpdateDrop(EX_ATTACK *const attack)
{
    M_DROP *const drop = attack->data;
    const SIDE_ID target = attack->target_side;
    switch (drop->state) {
    case 0:
        if (ExAttack_Fly(attack, &drop->flight, 90.0f)) {
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 9;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            drop->state = 1;
        }
        break;
    case 1:
        if (attack->timer.current <= 20) {
            break;
        }
        if (Player_CheckHitAreas(target, attack->pos, nullptr)
            == PLAYER_CONTACT_CLEARED) {
            drop->state = 2;
            ExAttack_Break(attack);
            break;
        }
        attack->pos = Vec3_Add(attack->pos, drop->velocity);
        if ((drop->velocity.x < 0.0f && attack->pos.x < -144.0f)
            || (drop->velocity.x > 0.0f && attack->pos.x > 144.0f)) {
            drop->velocity.x = -drop->velocity.x;
        }
        drop->velocity.y += 0.04f;
        if (drop->velocity.y > 3.0f) {
            drop->velocity.y = 3.0f;
        }
        Player_AddThreatCircle(target, attack->pos, 18.0f);
        return attack->pos.y < 480.0f;
    default:
        return attack->timer.current <= 20;
    }
    return true;
}

static const EX_ATTACK_TYPE m_Drop = { M_InitDrop, M_UpdateDrop, nullptr };

static const EX_ATTACK_TYPE m_NearDrop = {
    M_InitNearDrop,
    M_UpdateDrop,
    nullptr,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    while (combo->extra_points >= cost) {
        ExAttack_Send(0, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterReimu = {
    .sht_path = "pl00.sht",
    .ecl_path = "pl00.ecl",
    .hud_script = 10,
    .boss_script = 29,
    .anm_paths = { "pl00.anm", "pl00b.anm" },
    .focus_effect = 10,
    .effect_types = { 10, 29, 15, 42, 23 },
    .combo = M_SendCombo,
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
    .shots = { .update = { [1] = M_UpdateOrb } },
    .ex_attacks = { &m_Drop, &m_NearDrop },
};
