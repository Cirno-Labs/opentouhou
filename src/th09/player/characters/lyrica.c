#include "th09/effect_pool.h"
#include "th09/player/character.h"
#include "th09/session.h"

#include "core/base/color.h"
#include "core/math/common.h"

// Lyrica's part of the player (pl06): shots fired from the effect in the
// side's reserved slot 5 or while it does not run, and a focus band
// that reaches up and down the play area.

#define M_EFFECT_SLOT 5

// Starts the effect that the other shots fire from. It fires no bullet.
static bool M_FireEffect(
    const SIDE_ID side, [[maybe_unused]] PLAYER_BULLET *const bullet,
    const int32_t frame, const SHOT *const shot)
{
    if (frame == shot->frame) {
        EffectPool_SpawnReserved(
            side, EFFECT_SHOT_SOURCE, g_Players[side].pos, M_EFFECT_SLOT,
            COLOR_WHITE);
    }
    return false;
}

// Fires the shot on its frame while the effect does not run.
static bool M_FireUnlessEffect(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (EffectPool_GetReserved(side, M_EFFECT_SLOT)->active
        || frame != shot->frame) {
        return false;
    }
    Player_FireShot(side, bullet, shot);
    return true;
}

// Fires the shot on its frame from the effect, straight up at its speed.
static bool M_FireFromEffect(
    const SIDE_ID side, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (frame != shot->frame) {
        return false;
    }
    Player_FireShot(side, bullet, shot);
    bullet->pos = EffectPool_GetReserved(side, M_EFFECT_SLOT)->pos;
    bullet->angle = -MATH_HALF_PI;
    bullet->velocity.x = 0.0f;
    bullet->velocity.y = -shot->speed;
    return true;
}

// Returns whether pos is within the focus effect's radius across.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    const float dx = player->pos.x - pos.x;
    const float radius = player->effects.focus_character->radius;
    return dx * dx < radius * radius;
}

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t rank = g_Session->rank.value;
    while (combo->extra_points >= 100 - rank * 3) {
        // ex_attack: send extra attack 15 from pos to the other side.
        combo->extra_points -= (28 - rank) * 5;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterLyrica = {
    .sht_path = "pl06.sht",
    .ecl_path = "pl06.ecl",
    .anm_paths = { "pl06.anm", "pl06b.anm" },
    .focus_effect = 27,
    .effect_types = { 9, 29, 14, 41, 22 },
    .combo = M_SendCombo,
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
    .shots = {
        .fire = {
            [4] = M_FireEffect,
            [5] = M_FireUnlessEffect,
            [6] = M_FireFromEffect,
        },
    },
};
