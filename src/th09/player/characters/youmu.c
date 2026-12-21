#include "th09/anm.h"
#include "th09/effect_pool.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "stg/random.h"
#include "stg/timer.h"

// Youmu's part of the player (pl03): a slash that rises from the player,
// slowing it, and clears and damages a widening box above it, and an
// extra attack that lies in wait near the other player.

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
// red, green and alpha; blue stays. It keeps the last scale.
static void M_DrawAfterimages(const SIDE_ID side, PLAYER_BULLET *const bullet)
{
    const ANM_DRAW draw = Playfield_GetDraw(side);
    const uint32_t color = bullet->vm.color;
    const int32_t alpha = (int32_t)(color >> 24);
    const int32_t red = (int32_t)(color >> 16 & 0xff);
    const int32_t green = (int32_t)(color >> 8 & 0xff);
    for (int32_t i = 0; i < M_DRAWN_POINTS; i++) {
        if (bullet->trail[i].x == M_TRAIL_END) {
            break;
        }
        bullet->vm.scale_x = 3.0f - (float)i * 0.33333334f;
        bullet->vm.scale_y = 4.0f - (float)i * 0.33333334f;
        const uint32_t a = (uint32_t)(alpha * i / 4 + 0x3f);
        const uint32_t r = (uint32_t)(red * i / 4 + 0x3f);
        const uint32_t g = (uint32_t)(green * i / 4 + 0x3f);
        bullet->vm.color = a << 24 | r << 16 | g << 8 | (color & 0xff);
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

typedef struct {
    int32_t state;
    EX_ATTACK_FLIGHT flight;
} M_MINE;

// Type 13: lands within 128 of the other side's player, kept inside the
// play area and above its bottom.
static bool M_InitMine(EX_ATTACK *const attack)
{
    M_MINE *const mine = ExAttack_Alloc(attack, 1, sizeof(*mine));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&mine->flight);
    const VEC3 player = g_Players[attack->target_side].pos;
    VEC3 *const landing = &mine->flight.landing;
    landing->x = Random_F32SignedInRange(128.0f) + player.x;
    landing->y = Random_F32SignedInRange(128.0f) + player.y;
    if (landing->y > 432.0f) {
        landing->y = 432.0f;
    }
    if (landing->x < -128.0f) {
        landing->x = -128.0f;
    } else if (landing->x > 128.0f) {
        landing->x = 128.0f;
    }
    ExAttack_AimFlight(attack, &mine->flight);
    return true;
}

// Flies in for 180 frames, then sits there shedding effect 9 every other
// frame, from frame 20 a circle of 14, until a clearing area takes it or
// 300 frames pass.
static bool M_UpdateMine(EX_ATTACK *const attack)
{
    M_MINE *const mine = attack->data;
    const SIDE_ID target = attack->target_side;
    switch (mine->state) {
    case 0:
        if (ExAttack_Fly(attack, &mine->flight, 180.0f)) {
            const int32_t script = PLAYER_FIRST_SPRITE(attack->side) + 9;
            Anm_StartScriptAtOrigin(&attack->vms[0], script);
            mine->state = 1;
        }
        break;
    case 1:
        if (Timer_HasTicked(&attack->timer) && attack->timer.current % 2 == 0) {
            EffectPool_Spawn(target, 9, attack->pos, 1, 0xffffffffu);
        }
        if (attack->timer.current <= 20) {
            break;
        }
        if (Player_CheckHitAreas(target, attack->pos, nullptr)
            == PLAYER_CONTACT_CLEARED) {
            mine->state = 2;
            ExAttack_Break(attack);
        } else {
            Player_AddThreatCircle(target, attack->pos, 14.0f);
        }
        if (attack->timer.current > 300) {
            mine->state = 2;
            ExAttack_Break(attack);
        }
        break;
    default:
        return attack->timer.current <= 20;
    }
    return true;
}

static const EX_ATTACK_TYPE m_Mine = { M_InitMine, M_UpdateMine, nullptr };

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    while (combo->extra_points >= 70 - g_Session->rank.value * 3) {
        ExAttack_Send(13, side, pos);
        combo->extra_points -= 70;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterYoumu = {
    .sht_path = "pl03.sht",
    .ecl_path = "pl03.ecl",
    .hud_script = 10,
    .boss_script = 31,
    .anm_paths = { "pl03.anm", "pl03b.anm" },
    .focus_effect = 18,
    .effect_types = { 10, 31, 15, 45, 23 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Mine },
    .is_near = Player_IsInFocusCircle,
    .hold_rise = 1.0f,
    .shots = {
        .fire = { [3] = M_FireSlash },
        .update = { [4] = M_UpdateSlash },
        .draw = { [2] = M_DrawAfterimages },
        .hit = { [2] = M_PassOn },
    },
};
