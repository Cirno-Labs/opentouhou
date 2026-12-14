#include "th09/anm.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "stg/timer.h"

// Youmu's part of the player (pl03): a slash that rises from the player,
// slowing it, and clears and damages a widening box above it.

#define M_SLASH_SPEED -24.0f
#define M_SLOW 0.5f
#define M_SLOW_FRAMES 15
#define M_TRAIL_END -999.0f
#define M_DRAWN_POINTS 4

// Fires the slash on the shot's frame, rising at 24, and slows the player.
static bool M_FireSlash(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (frame != shot->frame) {
        return false;
    }
    Player_FireShot(side, bullet, shot);
    bullet->velocity.x = 0.0f;
    bullet->velocity.y = M_SLASH_SPEED;
    Player_ScaleMove(side, M_SLOW);
    return true;
}

// Keeps the slash on the player, raised by its velocity, which falls by 1
// a frame, and lets the player move freely after 15 frames. While it
// flies, starts a DAMAGE box and a CLEAR box above it for this frame that
// widen with its age.
static bool M_UpdateSlash(const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    bullet->pos = g_Players[side].pos;
    bullet->pos.y += bullet->velocity.y;
    bullet->velocity.y -= 1.0f;
    if (bullet->timer.current >= M_SLOW_FRAMES) {
        Player_ScaleMove(side, 1.0f);
    }
    if (bullet->state == PLAYER_BULLET_FLYING) {
        const float width = Timer_GetFloat(&bullet->timer) + 80.0f;
        VEC3 at = bullet->pos;
        at.y -= 16.0f;
        at.x -= (width - 96.0f) * 0.5f;
        Player_AddArea(side, PLAYER_AREA_DAMAGE, at, width, 40.0f, 15, 0, 0);
        Player_AddArea(side, PLAYER_AREA_CLEAR, at, width, 30.0f, 0, 0, 0);
    }
    return false;
}

// Draws the bullet where it is once for each of the first four points of
// its trail up to its end, shrinking and brightening from a quarter of its
// color. It keeps the last scale.
static void M_DrawAfterimages(const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    const ANM_DRAW draw = Playfield_GetDraw(side);
    const uint32_t color = bullet->vm.color;
    const int32_t alpha = (int32_t)(color >> 24);
    const int32_t green = (int32_t)(color >> 8 & 0xff);
    const int32_t blue = (int32_t)(color & 0xff);
    for (int32_t i = 0; i < M_DRAWN_POINTS; i++) {
        if (bullet->trail[i].x == M_TRAIL_END) {
            break;
        }
        bullet->vm.scale_x = 3.0f - (float)i * 0.33333334f;
        bullet->vm.scale_y = 4.0f - (float)i * 0.33333334f;
        const uint32_t a = (uint32_t)(alpha * i / 4 + 0x3f);
        const uint32_t g = (uint32_t)(green * i / 4 + 0x3f);
        const uint32_t b = (uint32_t)(blue * i / 4 + 0x3f);
        bullet->vm.color = a << 24 | (color & 0x00ff0000) | g << 8 | b;
        Anm_Draw(&bullet->vm, &draw);
    }
    bullet->vm.color = color;
}

// Passes over what it hits.
static bool M_PassOn(
    [[maybe_unused]] const SIDE_ID side,
    [[maybe_unused]] PLAYER_BULLET *const bullet, [[maybe_unused]] VEC3 pos)
{
    return true;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    while (combo->extra_points >= 70 - g_Session->rank.value * 3) {
        // ex_attack: send extra attack 13 from pos to the other side.
        combo->extra_points -= 70;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterYoumu = {
    .sht_path = "pl03.sht",
    .ecl_path = "pl03.ecl",
    .anm_paths = { "pl03.anm", "pl03b.anm" },
    .focus_effect = 18,
    .effect_types = { 10, 31, 15, 45, 23 },
    .combo = M_SendCombo,
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
    .shots = {
        .fire = { [3] = M_FireSlash },
        .update = { [4] = M_UpdateSlash },
        .draw = { [2] = M_DrawAfterimages },
        .hit = { [2] = M_PassOn },
    },
};
