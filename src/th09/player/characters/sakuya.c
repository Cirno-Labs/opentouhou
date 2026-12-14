#include "th09/anm.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <math.h>

// Sakuya's part of the player (pl02): a laser that trails damage down the
// play area, knives that stand still and turn to the orb target, and the
// focus arc.

#define M_LASER_FRAMES 30
#define M_LASER_TRAIL 15 // its damage boxes, at every other point
#define M_TRAIL_END -999.0f
#define M_AIM_FRAME 30
#define M_LEFT_OF_PLAY_AREA -144.0f

// The frames left of each side's laser, which every laser bullet of the
// side counts down.
static int32_t m_LaserFrames[SIDE_SHARED];

// Fires the laser on the shot's frame for 30 frames, keeping its x offset
// in velocity.z, with an empty trail.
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

// Keeps the laser on the player, reaching to the top, with its trail
// falling behind it and a 4 by 448 SPELL box at every other trail point
// while the side's laser runs. Returns whether it ended.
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

// Draws the laser's sprite at each point of its trail, twice trail_length
// of them up to the end, fading out along it.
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

// Fires a knife on the shot's frame, standing still at the shot's angle.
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

// On frame 30, sends a flying knife at the orb target turned by its angle,
// or straight up while the target is left of the play area.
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
    bullet->velocity.x = cosf(angle) * bullet->speed;
    bullet->velocity.y = sinf(angle) * bullet->speed;
    bullet->angle = angle;
    return false;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = (45 - g_Session->rank.value) * 2;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 3 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterSakuya = {
    .sht_path = "pl02.sht",
    .ecl_path = "pl02.ecl",
    .anm_paths = { "pl02.anm", "pl02b.anm" },
    .focus_effect = 17,
    .effect_types = { 19, 38, 24, 45, 32 },
    .combo = M_SendCombo,
    .is_near = Player_IsInFocusArc,
    .hold_rise = 0.0f,
    .shots = {
        .fire = { [1] = M_FireLaser, [2] = M_FireKnife },
        .update = { [2] = M_UpdateLaser, [3] = M_UpdateKnife },
        .draw = { [1] = M_DrawLaser },
    },
};
