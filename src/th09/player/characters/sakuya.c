#include "th09/anm.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#define M_LASER_FRAMES 30
#define M_LASER_TRAIL 15 // its damage boxes, at every other point
#define M_TRAIL_END -999.0f
#define M_AIM_FRAME 30
#define M_LEFT_OF_PLAY_AREA -144.0f

static int32_t m_LaserFrames[SIDE_SHARED];

static bool M_FireLaser(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (frame != shot->frame) {
        return false;
    }
    m_LaserFrames[side] = M_LASER_FRAMES;
    bullet->velocity.z = shot->offset_x;
    bullet->trail_length = M_LASER_TRAIL;
    Player_FireShot(side, bullet, shot);
    bullet->type = 2;
    for (int32_t i = PLAYER_TRAIL_COUNT - 1; i >= 0; i--) {
        bullet->trail[i].x = M_TRAIL_END;
    }
    bullet->pos.x = M_TRAIL_END;
    return true;
}

static bool M_UpdateLaser(const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    if (m_LaserFrames[side] <= 0) {
        m_LaserFrames[side] = 0;
        bullet->state = PLAYER_BULLET_FREE;
        return true;
    }
    bullet->pos = g_Players[side].pos;
    bullet->pos.x += bullet->velocity.z;
    bullet->pos.z = 0.44f;
    bullet->size.y = bullet->pos.y;
    bullet->vm.scale_y = bullet->pos.y * 0.071428575f;
    bullet->pos.y *= 0.5f;
    for (int32_t i = PLAYER_TRAIL_COUNT - 1; i > 0; i--) {
        bullet->trail[i] = bullet->trail[i - 1];
        bullet->trail[i].y -= 1.0f;
    }
    for (int32_t i = 0; i < bullet->trail_length; i++) {
        const VEC3 at = bullet->trail[i * 2];
        if (at.x >= -900.0f) {
            Player_AddArea(side, PLAYER_AREA_SPELL, at, 4.0f, 448.0f, 1, 1, 0);
        }
    }
    bullet->trail[0] = bullet->pos;
    m_LaserFrames[side]--;
    return false;
}

static void M_DrawLaser(const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    const ANM_DRAW draw = Playfield_GetDraw(side);
    const uint32_t color = bullet->vm.color;
    const int32_t alpha = (int32_t)(color >> 24);
    const int32_t count = bullet->trail_length * 2;
    for (int32_t i = 0; i < count; i++) {
        if (bullet->trail[i].x == M_TRAIL_END) {
            break;
        }
        VEC3 at = bullet->trail[i];
        at.z = 0.0f;
        bullet->vm.pos = Playfield_ToScreen(side, at);
        const uint32_t faded = (uint32_t)(alpha - alpha * i / count);
        bullet->vm.color = (color & 0x00ffffff) | faded << 24;
        Anm_Draw(&bullet->vm, &draw);
    }
    bullet->vm.color = color;
}

static bool M_FireKnife(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (frame != shot->frame) {
        return false;
    }
    Player_FireShot(side, bullet, shot);
    bullet->velocity.x = 0.0f;
    bullet->velocity.y = 0.0f;
    bullet->angle = shot->angle;
    return true;
}

static bool M_UpdateKnife(const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    if (bullet->state != PLAYER_BULLET_FLYING
        || bullet->timer.current != M_AIM_FRAME) {
        return false;
    }
    const VEC3 target = g_Players[side].orb_target;
    float angle = -MATH_HALF_PI;
    if (target.x >= M_LEFT_OF_PLAY_AREA) {
        const float dx = target.x - bullet->pos.x;
        const float dy = target.y - bullet->pos.y;
        if (dy == 0.0f && dx == 0.0f) {
            angle = bullet->angle + MATH_HALF_PI;
        } else {
            angle = X87_Atan2(dy, dx) + bullet->angle;
        }
    }
    angle = Angle_AddNormalize(angle, 0.0f);
    X87_SinCosScale(
        angle, bullet->speed, &bullet->velocity.x, &bullet->velocity.y);
    bullet->angle = angle;
    return false;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    VEC3 trail[32]; // where it was, newest first
} M_KNIVES;

static void M_DragTrail(EX_ATTACK *const attack, M_KNIVES *const knives)
{
    for (int32_t i = 31; i > 0; i--) {
        knives->trail[i] = knives->trail[i - 1];
    }
    knives->trail[0] = attack->pos;
    for (int32_t i = 1; i < 5; i++) {
        const VEC3 point = knives->trail[i * 6];
        attack->vms[i].pos_offset = Vec3_Sub(point, attack->pos);
    }
}

static bool M_IsOffScreen(const VEC3 pos)
{
    return pos.x < -32.0f || pos.x > 672.0f || pos.y < -32.0f || pos.y > 512.0f;
}

static void M_StartKnives(
    EX_ATTACK *const attack, M_KNIVES *const knives, const int32_t script)
{
    const int32_t first = PLAYER_FIRST_SPRITE(attack->side) + script;
    for (int32_t i = 0; i < 5; i++) {
        Anm_StartScriptAtOrigin(&attack->vms[i], first + i);
    }
    for (int32_t i = 0; i < 32; i++) {
        knives->trail[i] = attack->pos;
    }
}

static bool M_InitKnives(EX_ATTACK *const attack)
{
    M_KNIVES *const knives = ExAttack_Alloc(attack, 5, sizeof(*knives));
    const VEC3 player = g_Players[attack->target_side].pos;
    const VEC3 target = Playfield_ToScreen(attack->target_side, player);
    VEC3 pos = Playfield_ToScreen(attack->side, attack->pos);
    pos.z = 0.0f;
    Playfield_SetCamera(attack->side);
    attack->pos = pos;
    attack->layer = SIDE_SHARED;
    const float angle = X87_Atan2(target.y - pos.y, target.x - pos.x);
    attack->angle = angle;
    X87_SinCosScale(angle, 3.5f, &knives->velocity.x, &knives->velocity.y);
    M_StartKnives(attack, knives, 9);
    ExAttack_SendFollower(4, attack, pos);
    return true;
}

static bool M_UpdateKnives(EX_ATTACK *const attack)
{
    M_KNIVES *const knives = attack->data;
    const SIDE_ID target = attack->target_side;
    if (knives->state != 0) {
        return attack->timer.current < 15;
    }
    M_DragTrail(attack, knives);
    Playfield_SetCamera(target);
    const VEC3 points[3] = {
        Playfield_FromScreen(target, attack->pos),
        Playfield_FromScreen(target, knives->trail[12]),
        Playfield_FromScreen(target, knives->trail[24]),
    };
    for (int32_t i = 0; i < 3; i++) {
        const VEC3 point = { points[i].x, points[i].y, 0.0f };
        if (Player_CheckHitAreas(target, point, nullptr)
            == PLAYER_CONTACT_CLEARED) {
            knives->state = 1;
            ExAttack_Break(attack);
            return true;
        }
    }
    if (attack->timer.current >= 30) {
        attack->pos = Vec3_Add(attack->pos, knives->velocity);
        return !M_IsOffScreen(knives->trail[31]);
    }
    return true;
}

static bool M_InitShadowKnives(EX_ATTACK *const attack)
{
    M_KNIVES *const knives = ExAttack_Alloc(attack, 5, sizeof(*knives));
    Playfield_SetCamera(attack->target_side);
    const VEC3 pos = Playfield_FromScreen(attack->target_side, attack->pos);
    attack->pos.x = pos.x;
    attack->pos.y = pos.y;
    attack->layer = attack->target_side;
    attack->angle = attack->parent->angle;
    const M_KNIVES *const parent = attack->parent->data;
    knives->velocity = parent->velocity;
    M_StartKnives(attack, knives, 14);
    return true;
}

static bool M_UpdateShadowKnives(EX_ATTACK *const attack)
{
    M_KNIVES *const knives = attack->data;
    if (knives->state != 0) {
        return attack->timer.current < 15;
    }
    M_DragTrail(attack, knives);
    const EX_ATTACK *const parent = attack->parent;
    const M_KNIVES *const theirs = parent->active ? parent->data : nullptr;
    if (theirs == nullptr || theirs->state != 0) {
        knives->state = 1;
        ExAttack_Break(attack);
        return true;
    }
    if (attack->timer.current < 30) {
        return true;
    }
    const SIDE_ID target = attack->target_side;
    attack->pos = Vec3_Add(attack->pos, knives->velocity);
    Player_AddThreatCircle(target, attack->pos, 12.0f);
    for (int32_t i = 1; i < 5; i++) {
        Player_AddThreatCircle(target, knives->trail[i * 6], 12.0f);
    }
    return !M_IsOffScreen(theirs->trail[24]);
}

static const EX_ATTACK_TYPE m_Knives = {
    M_InitKnives,
    M_UpdateKnives,
    nullptr,
};

static const EX_ATTACK_TYPE m_ShadowKnives = {
    M_InitShadowKnives,
    M_UpdateShadowKnives,
    nullptr,
};

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t cost = (45 - g_Session->rank.value) * 2;
    while (combo->extra_points >= cost) {
        ExAttack_Send(3, side, pos);
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterSakuya = {
    .sht_path = "pl02.sht",
    .ecl_path = "pl02.ecl",
    .hud_script = 19,
    .boss_script = 38,
    .anm_paths = { "pl02.anm", "pl02b.anm" },
    .focus_effect = 17,
    .effect_types = { 19, 38, 24, 45, 32 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Knives, &m_ShadowKnives },
    .is_near = Player_IsInFocusArc,
    .hold_rise = 0.0f,
    .shots = {
        .fire = { [1] = M_FireLaser, [2] = M_FireKnife },
        .update = { [2] = M_UpdateLaser, [3] = M_UpdateKnife },
        .draw = { [1] = M_DrawLaser },
    },
};
