#include "th06/anm.h"
#include "th06/bomb.h"
#include "th06/effect_pool.h"
#include "th06/item_pool.h"
#include "th06/screen_effect.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/strings.h"

#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/random.h"
#include "stg/timer.h"

#define M_ORB_SPRITES 4
#define M_ORB_FIRST_SCRIPT 0x485
#define M_ORB_FIRST_FRAME 60
#define M_ORB_LAST_FRAME 180
#define M_ORB_INTERVAL 16
#define M_ORB_BURST_DAMAGE 100
#define M_ORB_BURST_FRAMES 30
#define M_ORB_MAX_SPEED 10.0f
#define M_PILLAR_COUNT 4
#define M_PILLAR_FIRST_SCRIPT 0x489
#define M_COLOR_SHOCKWAVE COLOR_ARGB(0xff, 0x40, 0x40, 0xff)

// Holds the widths and heights of the pillars of Reimu B.
static const VEC2 m_PillarSizes[M_PILLAR_COUNT] = {
    { 62.0f, 448.0f },
    { 384.0f, 62.0f },
    { 62.0f, 448.0f },
    { 384.0f, 62.0f },
};

static void M_LaunchOrb(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const orb = &bomb->parts[i];
    orb->state = 1;
    orb->speed = 4.0f;
    orb->pos = bomb->player_pos;
    const float angle = Random_F32() * MATH_TWO_PI - MATH_PI;
    orb->velocity.x = X87_Cos(angle) * orb->speed;
    orb->velocity.y = X87_Sin(angle) * orb->speed;
    bomb->damage_boxes[i].damage_dealt = 0;
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        Anm_StartScriptAtOrigin(
            &bomb->vms[i * M_ORB_SPRITES + k], k + M_ORB_FIRST_SCRIPT);
    }
    Sound_PlayEffect(SOUND_EFFECT_GUN);
}

static void M_BurstOrb(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const orb = &bomb->parts[i];
    BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
    EffectPool_Spawn(
        (EFFECT_TYPE)(EFFECT_PARTICLE + 2), orb->pos, 8, COLOR_WHITE);
    EffectPool_Spawn(EFFECT_SHOCKWAVE, orb->pos, 1, M_COLOR_SHOCKWAVE);
    orb->state = 2;
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        bomb->vms[i * M_ORB_SPRITES + k].pending_interrupt = 1;
    }
    box->size.x = 256.0f;
    box->size.y = 256.0f;
    box->damage = 200;
    bomb->clear_areas[i].width = 256.0f;
    bomb->clear_areas[i].height = 256.0f;
    Sound_PlayEffect(SOUND_EFFECT_SHOT_0_LOUD);
    ScreenEffect_Shake(16, 8, 0);
}

// Steers a flying orb to the homing target, or to the player when there
// is none, and bursts it after 100 damage or in the last 30 frames.
static void M_SteerOrb(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const orb = &bomb->parts[i];
    BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
    const VEC3 aim =
        bomb->target.x > BOMB_NO_TARGET ? bomb->target : bomb->player_pos;
    float x = aim.x - orb->pos.x;
    float y = aim.y - orb->pos.y;
    float len = X87_Sqrt(x * x + y * y) / (orb->speed / 8.0f);
    if (len < 1.0f) {
        len = 1.0f;
    }
    x = x / len + orb->velocity.x;
    y = y / len + orb->velocity.y;
    len = X87_Sqrt(x * x + y * y);
    orb->speed = len > M_ORB_MAX_SPEED ? M_ORB_MAX_SPEED : len;
    if (orb->speed < 1.0f) {
        orb->speed = 1.0f;
    }
    orb->velocity.x = x * orb->speed / len;
    orb->velocity.y = y * orb->speed / len;
    box->size.x = 48.0f;
    box->size.y = 48.0f;
    box->pos = orb->pos;
    box->damage = 8;
    bomb->clear_areas[i] = (BOMB_CLEAR_AREA) {
        orb->pos.x,
        orb->pos.y,
        48.0f,
        48.0f,
    };
    if (box->damage_dealt >= M_ORB_BURST_DAMAGE
        || bomb->timer.current >= bomb->duration - M_ORB_BURST_FRAMES) {
        M_BurstOrb(bomb, i);
    }
}

// Launches an orb every 16 frames from frame 80 to frame 176, into parts
// 1 to 7. Frame 64 would launch into part 0, which stays unused.
static void M_ReimuA(BOMB *const bomb)
{
    TIMER *const timer = &bomb->timer;
    if (Bomb_EndIfOver(bomb)) {
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        Bomb_ShowName();
        bomb->duration = 300;
        bomb->invulnerable_frames = 360;
        for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
            bomb->parts[i].state = 0;
        }
        ItemPool_CollectAll();
        EffectPool_Spawn(
            EFFECT_SHOCKWAVE, bomb->player_pos, 1, M_COLOR_SHOCKWAVE);
        bomb->clear_areas[8] = (BOMB_CLEAR_AREA) {
            bomb->player_pos.x,
            bomb->player_pos.y,
            256.0f,
            256.0f,
        };
    }
    if (timer->current >= M_ORB_FIRST_FRAME && timer->current < M_ORB_LAST_FRAME
        && timer->current % M_ORB_INTERVAL == 0) {
        const int32_t i = (timer->current - M_ORB_FIRST_FRAME) / M_ORB_INTERVAL;
        if (i != 0) {
            M_LaunchOrb(bomb, i);
        }
    }
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        BOMB_PART *const orb = &bomb->parts[i];
        if (orb->state == 0) {
            continue;
        }
        if (orb->state == 1) {
            if (Timer_HasTicked(timer)) {
                M_SteerOrb(bomb, i);
            }
        } else if (Timer_HasTicked(timer)) {
            orb->state++;
            if (orb->state >= M_ORB_BURST_FRAMES) {
                orb->state = 0;
            }
        }
        orb->pos.x += orb->velocity.x;
        orb->pos.y += orb->velocity.y;
        for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
            Anm_Step(&bomb->vms[i * M_ORB_SPRITES + k]);
        }
    }
    Timer_Tick(timer);
}

// Keeps two vertical and two horizontal pillars through where the player
// started the bomb. The boxes follow the sprites on the odd frames only.
// The clear areas keep their sizes on the even frames too, so they stay
// at the places of the frame before.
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
        for (int32_t i = 0; i < M_PILLAR_COUNT; i++) {
            Anm_StartScriptAtOrigin(&bomb->vms[i], i + M_PILLAR_FIRST_SCRIPT);
        }
        Sound_PlayEffect(SOUND_EFFECT_POWER_1);
        bomb->parts[0].pos = (VEC3) { bomb->player_pos.x, 224.0f, 0.42f };
        bomb->parts[1].pos = (VEC3) { 192.0f, bomb->player_pos.y, 0.415f };
        bomb->parts[2].pos = (VEC3) { bomb->player_pos.x, 224.0f, 0.41f };
        bomb->parts[3].pos = (VEC3) { 192.0f, bomb->player_pos.y, 0.405f };
        ScreenEffect_Shake(60, 2, 6);
    } else {
        if (bomb->timer.current == BOMB_SHAKE_FRAME) {
            ScreenEffect_Shake(80, 20, 0);
        }
        for (int32_t i = 0; i < M_PILLAR_COUNT; i++) {
            bomb->clear_areas[i].width = m_PillarSizes[i].x;
            bomb->clear_areas[i].height = m_PillarSizes[i].y;
        }
        for (int32_t i = 0; i < M_PILLAR_COUNT; i++) {
            const BOMB_PART *const pillar = &bomb->parts[i];
            const ANM_VM *const vm = &bomb->vms[i];
            BOMB_CLEAR_AREA *const area = &bomb->clear_areas[i];
            BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
            Anm_Step(&bomb->vms[i]);
            if (!Bomb_IsBoxFrame(bomb, 2)) {
                continue;
            }
            area->x = pillar->pos.x + vm->pos_offset.x;
            area->y = pillar->pos.y + vm->pos_offset.y;
            box->size.x = area->width;
            box->size.y = area->height;
            box->pos = Vec3_Add(pillar->pos, vm->pos_offset);
            box->damage = 8;
        }
    }
    Bomb_FinishFrame(bomb);
}

static void M_DrawReimuA(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        if (bomb->parts[i].state == 0) {
            continue;
        }
        for (int32_t j = 0; j < 4; j++) {
            ANM_VM *const vm = &bomb->vms[i * 4 + j];
            Bomb_Place(vm, bomb->parts[i].pos, true);
            Anm_DrawUnrotated(vm, draw);
        }
    }
}

static void M_DrawReimuB(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < 4; i++) {
        ANM_VM *const vm = &bomb->vms[i];
        Bomb_Place(vm, bomb->parts[i].pos, true);
        Anm_Draw(vm, draw);
    }
}

const BOMB_STRATEGY g_BombReimu[SHOT_TYPE_COUNT] = {
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_NAME_REIMU_A,
        .update = M_ReimuA,
        .draw = M_DrawReimuA,
    },
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_NAME_REIMU_B,
        .update = M_ReimuB,
        .draw = M_DrawReimuB,
    },
};
