#include "th07/anm.h"
#include "th07/bomb.h"
#include "th07/effect_pool.h"
#include "th07/game_time.h"
#include "th07/item_pool.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#define M_ORB_COUNT 8
#define M_ORB_SPRITES 4
#define M_ORB_FIRST_SCRIPT 0x485
#define M_ORB_CLEARED_PARTS 0x20
#define M_ORB_BURST_FRAMES 30
#define M_ORB_BURST_DAMAGE 400
#define M_ORB_MAX_SPEED 10.0f
#define M_BARRIER_COUNT 4
#define M_BARRIER_FIRST_SCRIPT 0x489
#define M_BOUNDARY_SPRITES 3
#define M_BOUNDARY_FIRST_SCRIPT 0x48d
#define M_EFFECT_SPARKS ((EFFECT_TYPE)(EFFECT_PARTICLE + 2))
#define M_COLOR_SHOCKWAVE COLOR_ARGB(0xff, 0x40, 0x40, 0xff)

// Holds the widths and heights of the barriers of Reimu B.
static const VEC2 m_BarrierSizes[M_BARRIER_COUNT] = {
    { 62.0f, 448.0f },
    { 384.0f, 62.0f },
    { 62.0f, 448.0f },
    { 384.0f, 62.0f },
};

static void M_StepOrb(BOMB_PART *const orb)
{
    orb->pos.x += GameTime_GetSpeed() * orb->velocity.x;
    orb->pos.y += GameTime_GetSpeed() * orb->velocity.y;
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        Anm_Step(&orb->vms[k]);
    }
}

// Bursts orb i into a 256 box and a growing clear circle.
static void M_BurstOrb(
    BOMB *const bomb, const int32_t i, const float radius, const float growth,
    const int32_t frames)
{
    BOMB_PART *const orb = &bomb->parts[i];
    BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
    EffectPool_Spawn(M_EFFECT_SPARKS, orb->pos, 8, COLOR_WHITE);
    EffectPool_Spawn(EFFECT_SHOCKWAVE, orb->pos, 1, M_COLOR_SHOCKWAVE);
    orb->state = BOMB_PART_BURST;
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        orb->vms[k].pending_interrupt = 1;
    }
    box->pos = orb->pos;
    box->size.x = 256.0f;
    box->size.y = 256.0f;
    box->damage = M_ORB_BURST_DAMAGE;
    Bomb_AddClearCircle(orb->pos, radius, growth, frames, ITEM_STAR);
    Sound_PlayEffect(SOUND_EFFECT_SHOT_0_ALT);
    ScreenEffect_Shake(16, 8, 0);
}

static void M_SetOrbBox(BOMB *const bomb, const int32_t i)
{
    BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
    box->size.x = 48.0f;
    box->size.y = 48.0f;
    box->pos = bomb->parts[i].pos;
    box->damage = 8;
    Bomb_AddClearCircle(bomb->parts[i].pos, 128.0f, 0.0f, 0, ITEM_STAR);
}

static void M_StartOrbScripts(BOMB_PART *const orb)
{
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        Anm_StartScriptAtOrigin(&orb->vms[k], k + M_ORB_FIRST_SCRIPT);
    }
}

// Fans an orb out every 6 frames from frame 12, turning away from the side
// that the bomb started on. Each orb slows down, flies back and bursts once
// its speed falls below -10.
static void M_ReimuA(BOMB *const bomb)
{
    TIMER *const timer = &bomb->timer;
    if (Bomb_EndIfOver(bomb)) {
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        Bomb_ShowName();
        bomb->duration = 140;
        bomb->invulnerable_frames = 200;
        for (int32_t i = 0; i < M_ORB_CLEARED_PARTS; i++) {
            bomb->parts[i].state = BOMB_PART_FREE;
        }
        ItemPool_CollectAll();
        EffectPool_Spawn(
            EFFECT_SHOCKWAVE, bomb->player_pos, 1, M_COLOR_SHOCKWAVE);
        Bomb_AddClearCircle(bomb->player_pos, 32.0f, 8.0f, 16, ITEM_STAR);
        bomb->start_pos = bomb->player_pos;
        Bomb_SetDrain(bomb, 4000, 0.2f);
    }
    // Launches 12 orbs, though only the first 8 move: parts 8 to 11 start
    // their scripts, reset their boxes and queue a sound.
    if (Timer_HasTicked(timer) && timer->current >= 8 && timer->current < 80
        && timer->current % 6 == 0) {
        const int32_t i = (timer->current - 8) / 6;
        BOMB_PART *const orb = &bomb->parts[i];
        orb->state = BOMB_PART_FLYING;
        orb->speed = 15.0f;
        orb->pos = bomb->player_pos;
        const float angle = bomb->start_pos.x < 192.0f
            ? (float)i * MATH_TWO_PI / 8.0f - MATH_HALF_PI
            : (float)-i * MATH_TWO_PI / 8.0f - MATH_HALF_PI;
        orb->angle = Angle_AddNormalize(angle, 0.0f);
        orb->burst_timer = 0;
        bomb->damage_boxes[i].damage_dealt = 0;
        M_StartOrbScripts(orb);
        Sound_PlayEffect(SOUND_EFFECT_GUN);
    }
    for (int32_t i = 0; i < M_ORB_COUNT; i++) {
        BOMB_PART *const orb = &bomb->parts[i];
        BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
        if (orb->state == BOMB_PART_FREE) {
            continue;
        }
        if (orb->state == BOMB_PART_FLYING) {
            orb->speed -= 0.4f * GameTime_GetSpeed();
            X87_SinCosScale(
                orb->angle, orb->speed, &orb->velocity.x, &orb->velocity.y);
            if (orb->speed < -10.0f) {
                M_BurstOrb(bomb, i, 64.0f, 4.2666669f, 30);
                orb->velocity = (VEC3) {};
            }
            // Replaces the burst box of this frame.
            if (Timer_HasTicked(timer)) {
                M_SetOrbBox(bomb, i);
            }
        } else if (Timer_HasTicked(timer)) {
            box->pos = orb->pos;
            box->size.x = 256.0f;
            box->size.y = 256.0f;
            box->damage = 2;
            orb->burst_timer++;
            if (orb->burst_timer >= M_ORB_BURST_FRAMES) {
                orb->state = BOMB_PART_FREE;
            }
        }
        M_StepOrb(orb);
    }
    Timer_TickAt(timer, GameTime_GetSpeed());
}

static void M_LaunchHomingOrb(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const orb = &bomb->parts[i];
    orb->state = BOMB_PART_FLYING;
    orb->burst_timer = 0;
    orb->homing_speed = 8.0f;
    orb->pos = bomb->player_pos;
    const float angle = Random_F32() * MATH_TWO_PI - MATH_PI;
    X87_SinCosScale(
        angle, orb->homing_speed, &orb->velocity.x, &orb->velocity.y);
    bomb->damage_boxes[i].damage_dealt = 0;
    M_StartOrbScripts(orb);
    Sound_PlayEffect(SOUND_EFFECT_GUN);
}

// Steers a flying orb to the homing target, or to the player when there
// is none, and bursts it after 100 damage or in the last 30 frames. A burst
// orb keeps its velocity.
static void M_SteerOrb(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const orb = &bomb->parts[i];
    const VEC3 aim =
        bomb->target.x > BOMB_NO_TARGET ? bomb->target : bomb->player_pos;
    float x = aim.x - orb->pos.x;
    float y = aim.y - orb->pos.y;
    float len = X87_Sqrt(x * x + y * y) / (orb->homing_speed / 8.0f);
    if (len < 1.0f) {
        len = 1.0f;
    }
    x = x / len + orb->velocity.x;
    y = y / len + orb->velocity.y;
    len = X87_Sqrt(x * x + y * y);
    orb->homing_speed = len > M_ORB_MAX_SPEED ? M_ORB_MAX_SPEED : len;
    if (orb->homing_speed < 1.0f) {
        orb->homing_speed = 1.0f;
    }
    orb->velocity.x = x * orb->homing_speed / len;
    orb->velocity.y = y * orb->homing_speed / len;
    M_SetOrbBox(bomb, i);
    if (bomb->damage_boxes[i].damage_dealt >= 100
        || bomb->timer.current >= bomb->duration - M_ORB_BURST_FRAMES) {
        M_BurstOrb(bomb, i, 32.0f, 6.6666665f, 15);
    }
}

// Launches a homing orb every 16 frames from frame 80 to frame 176, into
// parts 1 to 7, and slows the player. Frame 64 would launch into part 0,
// which stays unused.
static void M_ReimuAFocused(BOMB *const bomb)
{
    TIMER *const timer = &bomb->timer;
    if (Bomb_EndIfOver(bomb)) {
        bomb->speed_scale = 1.0f;
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        Bomb_ShowName();
        bomb->duration = 300;
        bomb->invulnerable_frames = 360;
        for (int32_t i = 0; i < M_ORB_COUNT; i++) {
            bomb->parts[i].state = BOMB_PART_FREE;
        }
        ItemPool_CollectAll();
        EffectPool_Spawn(
            EFFECT_SHOCKWAVE, bomb->player_pos, 1, M_COLOR_SHOCKWAVE);
        Bomb_AddClearCircle(bomb->player_pos, 32.0f, 8.0f, 16, ITEM_STAR);
        Bomb_SetDrain(bomb, 5000, 0.22f);
        bomb->speed_scale = 0.6f;
    }
    // Has no tick test: below full speed, an orb launches again, with a new
    // angle, on every call of its frame.
    if (timer->current >= 60 && timer->current < 180
        && timer->current % 16 == 0) {
        const int32_t i = (timer->current - 60) / 16;
        if (i != 0) {
            M_LaunchHomingOrb(bomb, i);
        }
    }
    for (int32_t i = 0; i < M_ORB_COUNT; i++) {
        BOMB_PART *const orb = &bomb->parts[i];
        if (orb->state == BOMB_PART_FREE) {
            continue;
        }
        if (orb->state == BOMB_PART_FLYING) {
            if (Timer_HasTicked(timer)) {
                M_SteerOrb(bomb, i);
            }
        } else if (Timer_HasTicked(timer)) {
            orb->burst_timer++;
            if (orb->burst_timer >= M_ORB_BURST_FRAMES) {
                orb->state = BOMB_PART_FREE;
            }
        }
        M_StepOrb(orb);
    }
    Timer_TickAt(timer, GameTime_GetSpeed());
}

// Keeps two vertical and two horizontal barriers through where the player
// started the bomb. On the odd frames the clear areas and boxes follow the
// sprites; on the even frames the clear areas stay on the player.
static void M_ReimuB(BOMB *const bomb)
{
    if (Bomb_EndIfOver(bomb)) {
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 140;
        bomb->invulnerable_frames = 200;
        for (int32_t i = 0; i < M_BARRIER_COUNT; i++) {
            Anm_StartScriptAtOrigin(
                &bomb->parts[i].vms[0], i + M_BARRIER_FIRST_SCRIPT);
        }
        Sound_PlayEffect(SOUND_EFFECT_POWER_1);
        BOMB_PART *const parts = bomb->parts;
        parts[0].pos = (VEC3) { bomb->player_pos.x, 224.0f, 0.42f };
        parts[1].pos = (VEC3) { 192.0f, bomb->player_pos.y, 0.415f };
        parts[2].pos = (VEC3) { bomb->player_pos.x, 224.0f, 0.41f };
        parts[3].pos = (VEC3) { 192.0f, bomb->player_pos.y, 0.405f };
        ScreenEffect_Shake(60, 2, 6);
        Bomb_SetDrain(bomb, 3000, 0.17f);
    } else {
        if (bomb->timer.current == BOMB_SHAKE_FRAME) {
            ScreenEffect_Shake(80, 20, 0);
        }
        BOMB_CLEAR_AREA *areas[M_BARRIER_COUNT];
        for (int32_t i = 0; i < M_BARRIER_COUNT; i++) {
            areas[i] = Bomb_AddClearArea(
                bomb, bomb->player_pos, m_BarrierSizes[i].x,
                m_BarrierSizes[i].y, ITEM_STAR);
        }
        for (int32_t i = 0; i < M_BARRIER_COUNT; i++) {
            const BOMB_PART *const barrier = &bomb->parts[i];
            const ANM_VM *const vm = &barrier->vms[0];
            BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
            Anm_Step(&bomb->parts[i].vms[0]);
            if (!Timer_HasTicked(&bomb->timer)
                || bomb->timer.current % 2 == 0) {
                continue;
            }
            areas[i]->x = barrier->pos.x + vm->pos_offset.x;
            areas[i]->y = barrier->pos.y + vm->pos_offset.y;
            box->size.x = areas[i]->width;
            box->size.y = areas[i]->height;
            box->pos = Vec3_Add(barrier->pos, vm->pos_offset);
            box->damage = 16;
        }
    }
    Bomb_FinishFrame(bomb);
}

// Keeps a double boundary around where the player started the bomb, and
// slows the player. Its box acts on every call.
static void M_ReimuBFocused(BOMB *const bomb)
{
    BOMB_PART *const part = &bomb->parts[0];
    if (Bomb_EndIfOver(bomb)) {
        bomb->speed_scale = 1.0f;
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 190;
        bomb->invulnerable_frames = 250;
        for (int32_t i = 0; i < M_BOUNDARY_SPRITES; i++) {
            Anm_StartScriptAtOrigin(&part->vms[i], i + M_BOUNDARY_FIRST_SCRIPT);
        }
        Sound_PlayEffect(SOUND_EFFECT_POWER_1);
        ScreenEffect_Shake(60, 2, 6);
        bomb->start_pos = bomb->player_pos;
        Bomb_SetDrain(bomb, 3000, 0.17f);
        bomb->speed_scale = 0.4f;
        Bomb_AddClearCircle(bomb->player_pos, 192.0f, 0.384f, 210, ITEM_STAR);
    } else {
        if (bomb->timer.current == BOMB_SHAKE_FRAME) {
            ScreenEffect_Shake(80, 20, 0);
        }
        for (int32_t i = 0; i < M_BOUNDARY_SPRITES; i++) {
            Anm_Step(&part->vms[i]);
        }
        BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[0];
        box->size.x = 256.0f;
        box->size.y = 256.0f;
        box->pos = Vec3_Add(bomb->start_pos, part->vms[0].pos_offset);
        box->damage = 18;
    }
    Bomb_FinishFrame(bomb);
}

static void M_DrawOrbs(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_ORB_COUNT; i++) {
        BOMB_PART *const orb = &bomb->parts[i];
        if (orb->state == 0) {
            continue;
        }
        for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
            ANM_VM *const vm = &orb->vms[k];
            Bomb_Place(vm, Vec3_Add(orb->pos, vm->pos_offset));
            Anm_DrawUnrotated(vm, draw);
        }
    }
}

static void M_DrawReimuA(BOMB *const bomb, const ANM_DRAW *const draw)
{
    M_DrawOrbs(bomb, draw);
}

static void M_DrawReimuAFocused(BOMB *const bomb, const ANM_DRAW *const draw)
{
    M_DrawOrbs(bomb, draw);
}

static void M_DrawReimuB(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_BARRIER_COUNT; i++) {
        BOMB_PART *const barrier = &bomb->parts[i];
        ANM_VM *const vm = &barrier->vms[0];
        Bomb_Place(vm, Vec3_Add(barrier->pos, vm->pos_offset));
        Anm_Draw(vm, draw);
    }
}

static void M_DrawReimuBFocused(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_BOUNDARY_SPRITES; i++) {
        ANM_VM *const vm = &bomb->parts[0].vms[i];
        Bomb_Place(vm, Vec3_Add(bomb->start_pos, vm->pos_offset));
        Anm_Draw(vm, draw);
    }
}

const BOMB_STRATEGY g_BombReimu[SHOT_TYPE_COUNT * 2] = {
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_REIMU_A_UNFOCUSED,
        .update = M_ReimuA,
        .draw = M_DrawReimuA,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_REIMU_A_FOCUSED,
        .update = M_ReimuAFocused,
        .draw = M_DrawReimuAFocused,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_REIMU_B_UNFOCUSED,
        .update = M_ReimuB,
        .draw = M_DrawReimuB,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_REIMU_B_FOCUSED,
        .update = M_ReimuBFocused,
        .draw = M_DrawReimuBFocused,
    },
};
