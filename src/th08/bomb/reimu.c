#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/screen_effect.h"
#include "th08/sound.h"

#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <math.h>

#define M_ORB_COUNT 0x10
#define M_ORB_SCRIPT (PLAYER_FIRST_SCRIPT + 0x13)
#define M_SEAL_SCRIPT (PLAYER_FIRST_SCRIPT + 0x14)
#define M_SEAL_FIRST_PART 0x10
#define M_SPIN_FRAMES 40 // of the orbs circling out before they move on
#define M_SEAL_INTERVAL 20
#define M_ORB_BURST_FRAMES 30
#define M_ORB_TURN 0.05235988f
#define M_NO_ITEM 6
#define M_EFFECT_BURST ((EFFECT_TYPE)(EFFECT_PARTICLE + 2))
#define M_EFFECT_SEAL ((EFFECT_TYPE)49)
#define M_EFFECT_SEAL_RING ((EFFECT_TYPE)55)
#define M_COLOR_SHOCKWAVE COLOR_ARGB(0xff, 0x40, 0x40, 0xff)

// Holds the colors of the seals of the Last Word, by 20 frames of it.
static const uint32_t m_SealColors[7] = {
    0x8fffffffu, 0x8f0000ffu, 0x8fff00ffu, 0x8fff0000u,
    0x8fffff00u, 0x8f00ff00u, 0x8f00ffffu,
};

// Fans 16 orbs out from the player, each with a hit area of radius 96 and
// a hitbox of radius 64 dealing 5 every other frame, at most 200.
static void M_StartOrbs(BOMB *const bomb)
{
    EffectPool_Spawn(EFFECT_SHOCKWAVE, bomb->player_pos, 1, M_COLOR_SHOCKWAVE);
    float angle = -MATH_PI;
    for (int32_t i = 0; i < M_ORB_COUNT; i++) {
        BOMB_PART *const orb = &bomb->parts[i];
        Anm_StartScript(&orb->vms[0], M_ORB_SCRIPT);
        orb->angle = angle;
        angle += MATH_PI_RATIO(1, 8);
        orb->pos = bomb->player_pos;
        orb->trail[0] = orb->pos;
        orb->homing_speed = 0.0f;
        orb->state = BOMB_PART_FLYING;
        orb->hit_area = Player_AddHitAreaCircle(
            bomb->player_pos, 96.0f, 0.0f, 200, M_NO_ITEM);
        orb->hitbox = Player_AddBombHitboxCircle(orb->pos, 64.0f, 0.0f, 5, 200);
        orb->hitbox->damage_interval = 2;
        orb->hitbox->max_damage = 200;
        orb->hitbox->laser = true;
    }
    Sound_PlayEffect(SOUND_EFFECT_GUN);
}

// Turns an orb about where it started, at radius homing_speed.
static void M_Circle(BOMB_PART *const orb, const int32_t i)
{
    orb->angle =
        Angle_AddNormalize(orb->angle, i & 1 ? M_ORB_TURN : -M_ORB_TURN);
    const VEC3 old = orb->pos;
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(orb->angle, orb->homing_speed, &y, &x);
    orb->pos.x = x + orb->trail[0].x;
    orb->pos.y = y + orb->trail[0].y;
    orb->velocity = Vec3_Sub(orb->pos, old);
}

// Bursts an orb: its areas end, a hit area grows around the player and a
// hitbox of radius 64 grows around the orb, dealing damage every interval
// frames up to max_damage.
static void M_Burst(
    BOMB_PART *const orb, const VEC3 player_pos, const int32_t damage,
    const float growth, const int32_t frames, const int32_t interval,
    const int32_t max_damage)
{
    orb->hit_area->active = false;
    orb->hitbox->active = false;
    Player_AddHitAreaCircle(player_pos, 64.0f, 4.2666669f, 30, M_NO_ITEM);
    PLAYER_AREA *const hitbox =
        Player_AddBombHitboxCircle(orb->pos, 64.0f, growth, damage, frames);
    hitbox->damage_interval = interval;
    hitbox->max_damage = max_damage;
    EffectPool_Spawn(M_EFFECT_BURST, orb->pos, 8, COLOR_WHITE);
    orb->state = BOMB_PART_BURST;
    orb->vms[0].pending_interrupt = 1;
    Sound_PlayEffectAt(SOUND_EFFECT_SHOT_0_ALT, orb->pos.x);
    ScreenEffect_Shake(16, 8, 0);
}

// Steers an orb towards the homing target, or the player without one, at
// a speed from 1 to 10.
static void M_Home(const BOMB *const bomb, BOMB_PART *const orb)
{
    const VEC3 target =
        bomb->target.x > BOMB_NO_TARGET ? bomb->target : bomb->player_pos;
    float x = target.x - orb->pos.x;
    float y = target.y - orb->pos.y;
    float len = sqrtf(x * x + y * y) / (orb->homing_speed / 8.0f);
    if (len < 1.0f) {
        len = 1.0f;
    }
    x = x / len + orb->velocity.x;
    y = y / len + orb->velocity.y;
    len = sqrtf(x * x + y * y);
    orb->homing_speed = len > 10.0f ? 10.0f : len;
    if (orb->homing_speed < 1.0f) {
        orb->homing_speed = 1.0f;
    }
    orb->velocity.x = x * orb->homing_speed / len;
    orb->velocity.y = y * orb->homing_speed / len;
}

static void M_FollowOrb(BOMB_PART *const orb)
{
    orb->hit_area->x = orb->pos.x;
    orb->hit_area->y = orb->pos.y;
    orb->hitbox->x = orb->pos.x;
    orb->hitbox->y = orb->pos.y;
}

// Spins the orbs out for 40 frames, then homes them in on the target,
// clearing a circle of 128 around each. An orb bursts once it dealt 200,
// or 30 frames before the end, into a hitbox dealing 500 every 4 frames.
static void M_UpdateBomb(BOMB *const bomb)
{
    TIMER *const timer = &bomb->timer;
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 200, 260);
        M_StartOrbs(bomb);
    }
    if (timer->current < M_SPIN_FRAMES) {
        for (int32_t i = 0; i < M_ORB_COUNT; i++) {
            BOMB_PART *const orb = &bomb->parts[i];
            M_Circle(orb, i);
            orb->homing_speed += 3.2f;
        }
    } else {
        if (timer->current == M_SPIN_FRAMES) {
            for (int32_t i = 0; i < M_ORB_COUNT; i++) {
                BOMB_PART *const orb = &bomb->parts[i];
                const float vx = orb->velocity.x;
                const float vy = orb->velocity.y;
                orb->speed = sqrtf(vx * vx + vy * vy);
                orb->angle = X87_Atan2(vx, vy);
                orb->burst_timer = 0;
                orb->homing_speed = 8.0f;
            }
        }
        for (int32_t i = 0; i < M_ORB_COUNT; i++) {
            BOMB_PART *const orb = &bomb->parts[i];
            if (orb->state == BOMB_PART_FREE) {
                continue;
            }
            if (orb->state == BOMB_PART_FLYING && Timer_HasTicked(timer)) {
                M_Home(bomb, orb);
                Player_AddHitAreaCircle(orb->pos, 128.0f, 0.0f, 0, M_NO_ITEM);
                if (orb->hitbox->hits >= orb->hitbox->max_damage
                    || timer->current >= bomb->duration - 30) {
                    M_Burst(orb, bomb->player_pos, 500, 12.8f, 12, 4, 0);
                }
            }
            orb->pos.x += GameTime_GetSpeed() * orb->velocity.x;
            orb->pos.y += GameTime_GetSpeed() * orb->velocity.y;
        }
    }
    for (int32_t i = 0; i < M_ORB_COUNT; i++) {
        BOMB_PART *const orb = &bomb->parts[i];
        if (orb->state == BOMB_PART_FREE) {
            continue;
        }
        if (orb->state == BOMB_PART_FLYING) {
            M_FollowOrb(orb);
        } else if (Timer_HasTicked(timer)) {
            orb->burst_timer++;
            if (orb->burst_timer >= M_ORB_BURST_FRAMES) {
                orb->state = BOMB_PART_FREE;
            }
        }
        Anm_Step(&orb->vms[0]);
    }
}

static void M_DrawParts(
    BOMB *const bomb, const int32_t count, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < count; i++) {
        BOMB_PART *const part = &bomb->parts[i];
        if (part->state == BOMB_PART_FREE) {
            continue;
        }
        Bomb_Place(&part->vms[0], part->pos);
        Anm_DrawUnrotated(&part->vms[0], draw);
    }
}

static void M_DrawBomb(BOMB *const bomb, const ANM_DRAW *const draw)
{
    Bomb_Tint(bomb, 0x80404040u);
    M_DrawParts(bomb, M_ORB_COUNT, draw);
}

// Drops a seal every 20 frames on the homing target, or at random without
// one, with a growing hitbox dealing 400 every other frame.
static void M_DropSeal(BOMB *const bomb)
{
    BOMB_PART *const seal = &bomb->parts[bomb->spawn_count + M_SEAL_FIRST_PART];
    Anm_StartScript(&seal->vms[0], M_SEAL_SCRIPT);
    bomb->spawn_count = 1;
    seal->state = BOMB_PART_FLYING;
    const uint32_t color =
        m_SealColors[(uint32_t)(bomb->timer.current / M_SEAL_INTERVAL) % 7];
    VEC3 target = bomb->target;
    if (target.x <= BOMB_NO_TARGET) {
        target.x = Random_F32InRange(320.0f) + 32.0f;
        target.y = Random_F32InRange(384.0f) + 32.0f;
        target.z = 0.0f;
    }
    seal->pos = target;
    EffectPool_Spawn(M_EFFECT_SEAL, seal->pos, 1, color);
    EffectPool_Spawn(M_EFFECT_SEAL_RING, seal->pos, 1, color);
    seal->hit_area =
        Player_AddHitAreaCircle(target, 64.0f, 4.2666669f, 30, M_NO_ITEM);
    seal->hitbox =
        Player_AddBombHitboxCircle(target, 64.0f, 8.5333338f, 400, 15);
    seal->hitbox->damage_interval = 2;
    Sound_PlayEffectAt(SOUND_EFFECT_SHOT_0_ALT, seal->pos.x);
    ScreenEffect_Shake(16, 8, 0);
    ScreenEffect_Flash(8, 1, color);
}

// Spins the orbs out from the player, odd ones slower, for the whole Last
// Word; each bursts in turn from 40 frames before the end. From frame 40
// on, seals drop every 20 frames.
static void M_UpdateLastWord(BOMB *const bomb)
{
    TIMER *const timer = &bomb->timer;
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 200, 260);
        M_StartOrbs(bomb);
        bomb->spawn_count = 0;
    }
    for (int32_t i = 0; i < M_ORB_COUNT; i++) {
        BOMB_PART *const orb = &bomb->parts[i];
        if (orb->state == BOMB_PART_FLYING) {
            M_Circle(orb, i);
            if (timer->current < M_SPIN_FRAMES) {
                orb->homing_speed += i & 1 ? 1.2f : 2.4f;
            }
            if (timer->current >= bomb->duration - 40 - i) {
                M_Burst(orb, bomb->player_pos, 25, 8.5333338f, 15, 5, 50);
            }
            M_FollowOrb(orb);
        }
        Anm_Step(&orb->vms[0]);
    }
    if (timer->current >= M_SPIN_FRAMES
        && timer->current % M_SEAL_INTERVAL == 0) {
        M_DropSeal(bomb);
    }
    for (int32_t i = M_SEAL_FIRST_PART; i < BOMB_PART_COUNT; i++) {
        BOMB_PART *const seal = &bomb->parts[i];
        if (seal->state == BOMB_PART_FREE) {
            continue;
        }
        M_FollowOrb(seal);
        if (Anm_Step(&seal->vms[0])) {
            seal->state = BOMB_PART_FREE;
        }
    }
}

static void M_DrawLastWord(BOMB *const bomb, const ANM_DRAW *const draw)
{
    Bomb_Tint(bomb, 0x802020d0u);
    M_DrawParts(bomb, BOMB_PART_COUNT, draw);
}

const BOMB_STRATEGY g_BombReimu = {
    .bomb = {
        .update = M_UpdateBomb,
        .draw = M_DrawBomb,
        .name = STRING_BOMB_REIMU,
    },
    .last_word = {
        .update = M_UpdateLastWord,
        .draw = M_DrawLastWord,
        .name = STRING_BOMB_REIMU_LAST_WORD,
        .banner_sprite = 1,
    },
    .face = 0,
};
