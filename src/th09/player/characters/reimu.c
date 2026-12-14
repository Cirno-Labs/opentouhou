#include "th09/player/character.h"
#include "th09/session.h"

#include "core/math/x87.h"
#include "stg/timer.h"

// Reimu's part of the player (pl00): orbs that home in on the orb target,
// and the focus circle.

#define M_HOMING_FROM 40
#define M_NO_TARGET -900.0f
#define M_MAX_SPEED 10.0f

// From frame 40 on, on the frames its timer ticks, steers a flying orb to
// the orb target by up to a quarter of its speed, at 1 to 10, or speeds it
// up by a third up to 10 without a target. Turns it to its velocity.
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

static void M_SendCombo(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const VEC3 pos,
    PLAYER_COMBO *const combo)
{
    const int32_t cost = (28 - g_Session->rank.value) * 5;
    while (combo->extra_points >= cost) {
        // ex_attack: send extra attack 0 from pos to the other side.
        combo->extra_points -= cost;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterReimu = {
    .sht_path = "pl00.sht",
    .ecl_path = "pl00.ecl",
    .anm_paths = { "pl00.anm", "pl00b.anm" },
    .focus_effect = 10,
    .effect_types = { 10, 29, 15, 42, 23 },
    .combo = M_SendCombo,
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
    .shots = { .update = { [1] = M_UpdateOrb } },
};
