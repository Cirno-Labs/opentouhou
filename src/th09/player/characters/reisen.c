#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

// Reisen's part of the player (pl04): a focus circle beside the player,
// and extra attacks that burst near the other player.

// Returns whether pos is within the focus effect's radius of a point half
// a radius from the player, at a right angle to the effect's angle, on the
// side away from pos.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const EFFECT *const area = player->effects.focus_character;
    const float angle = Angle_AddNormalize(area->angle, MATH_HALF_PI);
    VEC3 offset = {};
    X87_SinCosScale(angle, area->radius * 0.5f, &offset.x, &offset.y);
    const float dx = pos.x - player->pos.x;
    const float dy = pos.y - player->pos.y;
    const VEC3 center = dx * offset.x + dy * offset.y > 0.0f
        ? Vec3_Sub(player->pos, offset)
        : Vec3_Add(player->pos, offset);
    const float cx = center.x - pos.x;
    const float cy = center.y - pos.y;
    return cx * cx + cy * cy < area->radius * area->radius;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
    float radius; // of the disc it bursts into
    float offsets[4][32]; // of the points of its four rings
} M_BURST;

// Type 14, from the combo: lands at random on the top of the other side,
// to fall about straight down.
static bool M_InitBurst(EX_ATTACK *const attack)
{
    M_BURST *const burst = ExAttack_Alloc(attack, 1, sizeof(*burst));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    const float heading =
        Random_F32InRange(MATH_PI_RATIO(1, 16)) + MATH_HALF_PI;
    X87_SinCosScale(heading, 2.0f, &burst->velocity.x, &burst->velocity.y);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&burst->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 8.0f;
    burst->flight.landing.x = Random_F32SignedInRange(half_width);
    burst->flight.landing.y = Random_F32InRange(128.0f);
    ExAttack_AimFlight(attack, &burst->flight);
    burst->radius = 4.0f;
    return true;
}

// Type 22, from an enemy: lands where the send aims, to fall at its
// heading. Leaves the target's view the camera.
static bool M_InitAimedBurst(EX_ATTACK *const attack)
{
    M_BURST *const burst = ExAttack_Alloc(attack, 1, sizeof(*burst));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    const EX_ATTACK_AIM aim = attack->aim;
    X87_SinCosScale(aim.heading, 2.0f, &burst->velocity.x, &burst->velocity.y);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&burst->flight);
    burst->flight.landing = (VEC3) { aim.landing.x, aim.landing.y, 0.0f };
    ExAttack_AimFlight(attack, &burst->flight);
    Playfield_SetCamera(attack->target_side);
    burst->radius = 4.0f;
    return true;
}

// Flies in for 90 frames, then falls until it leaves the bottom, a
// clearing area takes it or it comes within 96 of the player. There it
// hides and bursts into a disc that opens toward 64 for 30 frames, hitting
// at 0.8 of its radius until a clearing area takes it, then its rings
// scatter for 30 frames.
static bool M_UpdateBurst(EX_ATTACK *const attack)
{
    M_BURST *const burst = attack->data;
    const SIDE_ID target = attack->target_side;
    switch (burst->state) {
    case 0:
        if (ExAttack_Fly(attack, &burst->flight, 90.0f)) {
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 9;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            burst->state = 1;
        }
        return true;
    case 1: {
        const VEC3 diff = Vec3_Sub(g_Players[target].pos, attack->pos);
        attack->pos = Vec3_Add(attack->pos, burst->velocity);
        if (Player_CheckHitAreas(target, attack->pos, nullptr)
            == PLAYER_CONTACT_CLEARED) {
            return false;
        }
        if (attack->pos.y > 480.0f) {
            return false;
        }
        if (diff.x * diff.x + diff.y * diff.y < 9216.0f) {
            const int32_t pan =
                target != SIDE_P1 ? SOUND_SIDE_PAN : -SOUND_SIDE_PAN;
            Sound_PlayEffectPanned(SOUND_EFFECT_LASER_0, pan);
            attack->vms[0].shown = false;
            attack->vms[0].script = nullptr;
            attack->vms[0].color = COLOR_WHITE;
            burst->state = 2;
            Timer_Set(&attack->timer, 0);
        }
        return true;
    }
    case 2: {
        const float t = 1.0f - Timer_GetFloat(&attack->timer) * 0.020833334f;
        burst->radius = (1.0f - t * t) * 64.0f;
        if (attack->timer.current <= 1) {
            return true;
        }
        if (Player_CheckHitAreas(target, attack->pos, nullptr)
            == PLAYER_CONTACT_CLEARED) {
            burst->state = 3;
            Timer_Set(&attack->timer, 0);
        } else {
            Player_AddThreatCircle(target, attack->pos, burst->radius * 0.8f);
        }
        if (attack->timer.current >= 30) {
            burst->state = 3;
            Timer_Set(&attack->timer, 0);
        }
        return true;
    }
    default: {
        const float spread = Timer_GetFloat(&attack->timer);
        for (int32_t i = 0; i < 4; i++) {
            for (int32_t j = 0; j < 32; j++) {
                burst->offsets[i][j] = Random_F32SignedInRange(spread);
            }
        }
        return attack->timer.current < 30;
    }
    }
}

// Returns the screen vertex at radius along angle from the attack.
static ANM_FAN_VERTEX M_RimVertex(
    const EX_ATTACK *const attack, const float angle, const float radius,
    const uint32_t color)
{
    VEC3 pos = { 0.0f, 0.0f, 0.0f };
    X87_SinCosScale(angle, radius, &pos.x, &pos.y);
    pos = Vec3_Add(pos, attack->pos);
    return (ANM_FAN_VERTEX) { Playfield_ToScreen(attack->layer, pos), color };
}

// Once burst, draws a disc of the radius, red, and four rings about it
// pushed out by their offsets, fading over 30 frames as they scatter.
static void M_DrawBurst(EX_ATTACK *const attack, const ANM_DRAW *const draw)
{
    const M_BURST *const burst = attack->data;
    if (burst->state < 2) {
        return;
    }
    const float step = 0.2026834f;
    uint32_t alpha = 0xff;
    if (burst->state != 2) {
        alpha = (uint32_t)(0xff - attack->timer.current * 0xff / 30) & 0xff;
    }
    ANM_FAN_VERTEX vertices[0x21];
    const VEC3 center = Playfield_ToScreen(attack->layer, attack->pos);
    vertices[0] = (ANM_FAN_VERTEX) { center, (alpha / 2) << 24 | 0xffffff };
    float angle = -MATH_PI;
    for (int32_t i = 1; i <= 0x20; i++) {
        if (angle >= MATH_PI) {
            angle -= MATH_TWO_PI;
        }
        const uint32_t red = alpha << 24 | 0xff4040;
        vertices[i] = M_RimVertex(attack, angle, burst->radius, red);
        angle += step;
    }
    attack->vms[0].color = COLOR_WHITE;
    // The disc and rings blend as parts of vms[0], after its own sprite.
    ANM_DRAW part_draw = *draw;
    part_draw.part = draw->part + 1;
    Anm_DrawColoredFan(&attack->vms[0], vertices, 0x21, &part_draw);
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 0x20; j++) {
            if (angle >= MATH_PI) {
                angle -= MATH_TWO_PI;
            }
            const float out = burst->offsets[i][j] + burst->radius;
            const uint32_t white = alpha << 24 | 0xffffff;
            vertices[j] = M_RimVertex(attack, angle, out, white);
            angle += step;
        }
        part_draw.part = draw->part + (uint32_t)(i + 1) * 0x20;
        Anm_DrawColoredLineStrip(&attack->vms[0], vertices, 0x20, &part_draw);
        angle += 0.05067085f;
    }
}

static const EX_ATTACK_TYPE m_Burst = {
    M_InitBurst,
    M_UpdateBurst,
    M_DrawBurst,
};

static const EX_ATTACK_TYPE m_AimedBurst = {
    M_InitAimedBurst,
    M_UpdateBurst,
    M_DrawBurst,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    while (combo->extra_points >= cost) {
        ExAttack_Send(14, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterReisen = {
    .sht_path = "pl04.sht",
    .ecl_path = "pl04.ecl",
    .hud_script = 10,
    .boss_script = 29,
    .anm_paths = { "pl04.anm", "pl04b.anm" },
    .focus_effect = 26,
    .effect_types = { 10, 29, 15, 38, 23 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Burst, &m_AimedBurst },
    .is_near = M_IsNear,
    .hold_rise = 1.5f,
};
