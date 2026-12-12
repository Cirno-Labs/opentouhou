#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/screen_effect.h"
#include "th08/sound.h"

#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#define M_DRAWN_KNIFE_COUNT 0x60
#define M_FIRST_THROW 20
#define M_SPIN_START 30 // of a knife's frames, spinning in place to 70
#define M_AIM_FRAME 70
#define M_HIT_FRAMES 120 // a knife's areas last
#define M_NO_ITEM 6
#define M_SLOW 0.5f
#define M_COLOR_HIT COLOR_ARGB(0xff, 0xff, 0x80, 0xff)
#define M_COLOR_FLASH COLOR_ARGB(0x20, 0x80, 0x80, 0xff)

// Holds how a bomb throws its knives: count of them, two every 2 frames
// from frame 20 to throw_end, in a ring of ring_count, each with a hitbox
// dealing damage. Last Word knives flash the screen on some hits and burst
// in a ring as they aim.
typedef struct {
    bool last_word;
    int32_t count;
    int32_t ring_count;
    int32_t throw_end;
    int32_t script;
    int32_t hit_script;
    int32_t damage;
    uint32_t tint;
} M_KNIVES;

static const M_KNIVES m_BombKnives = {
    .last_word = false,
    .count = 0x60,
    .ring_count = 96,
    .throw_end = 116,
    .script = PLAYER_FIRST_SCRIPT + 0x16,
    .hit_script = PLAYER_FIRST_SCRIPT + 0x17,
    .damage = 20,
    .tint = 0x80404040u,
};

static const M_KNIVES m_LastWordKnives = {
    .last_word = true,
    .count = 0x80,
    .ring_count = 64,
    .throw_end = 148,
    .script = PLAYER_FIRST_SCRIPT + 0x14,
    .hit_script = PLAYER_FIRST_SCRIPT + 0x15,
    .damage = 30,
    .tint = 0x80202080u,
};

// Grows a ring of 12 segments by 8 every frame.
static bool M_UpdateAimRing(EFFECT *const effect)
{
    effect->radius += 8.0f;
    effect->ring.segments = 0xc;
    effect->ring.width = 32.0f;
    return true;
}

// Throws knife i from 24 out of the player, with a hit area and a hitbox
// of radius 32.
static void M_Throw(
    BOMB *const bomb, const M_KNIVES *const knives, const int32_t i)
{
    BOMB_PART *const knife = &bomb->parts[i];
    knife->state = BOMB_PART_FLYING;
    Anm_StartScriptAtOrigin(&knife->vms[0], knives->script);
    float angle = (float)i * MATH_TWO_PI / (float)knives->ring_count - MATH_PI;
    if (knives->last_word) {
        angle = Angle_AddNormalize(angle, 0.0f);
    }
    knife->angle = angle;
    knife->speed = Random_F32InRange(1.0f) + 0.5f;
    knife->speed_step = Random_F32InRange(0.1f) + 0.03f;
    // Draws below 1, so every knife spins the negative way.
    knife->acceleration.x =
        Random_U16InRange(1) != 0 ? 0.15707964f : -0.15707964f;
    X87_SinCosScale(
        knife->angle, 24.0f, &knife->velocity.x, &knife->velocity.y);
    knife->pos = Vec3_Add(bomb->player_pos, knife->velocity);
    Timer_Set(&knife->timer, 0);
    knife->velocity.z = 0.0f;
    knife->hit_area =
        Player_AddHitAreaCircle(knife->pos, 32.0f, 0.0f, 500, M_NO_ITEM);
    knife->hitbox = Player_AddBombHitboxCircle(
        knife->pos, 32.0f, 0.0f, knives->damage, 500);
}

static void M_EndAreas(BOMB_PART *const knife)
{
    knife->hitbox->active = false;
    knife->hit_area->active = false;
    knife->hit_area = nullptr;
    knife->hitbox = nullptr;
}

// Flies knife i out, spins it in place from its frame 30 to 70, then sends
// it at the homing target at speed 14. Its areas follow it until its first
// hit, which bursts it, or its frame 120.
static void M_Move(
    BOMB *const bomb, const M_KNIVES *const knives, const int32_t i)
{
    BOMB_PART *const knife = &bomb->parts[i];
    const int32_t frame = knife->timer.current;
    if (frame < M_SPIN_START || frame >= M_AIM_FRAME) {
        if (Timer_HasTicked(&knife->timer) && frame == M_AIM_FRAME) {
            const VEC3 target = bomb->target;
            if (target.x > BOMB_NO_TARGET) {
                const float to =
                    X87_Atan2(target.y - knife->pos.y, target.x - knife->pos.x);
                knife->angle = Angle_AddNormalize(to, 0.0f);
            }
            knife->speed = 14.0f;
            if (knives->last_word) {
                EFFECT *const ring = EffectPool_Spawn(
                    EFFECT_BOMB_RING + 5, knife->pos, 1, COLOR_WHITE);
                ring->update = M_UpdateAimRing;
            }
        }
        knife->speed += knife->speed_step;
        X87_SinCosScale(
            knife->angle, knife->speed, &knife->velocity.x, &knife->velocity.y);
    } else {
        knife->angle = Angle_AddNormalize(knife->angle, knife->acceleration.x);
        knife->velocity.x = 0.0f;
        knife->velocity.y = 0.0f;
    }
    if (knife->hitbox != nullptr) {
        knife->hitbox->x = knife->pos.x;
        knife->hitbox->y = knife->pos.y;
        knife->hit_area->x = knife->pos.x;
        knife->hit_area->y = knife->pos.y;
        if (frame >= M_HIT_FRAMES) {
            M_EndAreas(knife);
        } else if (knife->hitbox->hits > 0) {
            if (!knives->last_word) {
                Anm_StartScriptAtOrigin(&knife->vms[0], knives->hit_script);
            } else if (i % 3 == 0) {
                ScreenEffect_Flash(2, 1, M_COLOR_FLASH);
            }
            EffectPool_Spawn(EFFECT_EXPLOSION, knife->pos, 1, M_COLOR_HIT);
            if (knives->last_word) {
                Anm_StartScriptAtOrigin(&knife->vms[0], knives->hit_script);
            }
            M_EndAreas(knife);
            Sound_PlayEffectAt(SOUND_EFFECT_SLASH_QUIET, knife->pos.x);
        }
    }
    knife->pos = Vec3_Add(knife->pos, knife->velocity);
    Anm_Step(&knife->vms[0]);
    Timer_TickAt(&knife->timer, GameTime_GetSpeed());
}

// Throws the knives in a ring from the player, two every 2 frames, and
// slows the player to half. Stops at a knife that is still flying.
static void M_Update(BOMB *const bomb, const M_KNIVES *const knives)
{
    const int32_t frame = bomb->timer.current;
    if (frame >= 0 && frame <= 60) {
        bomb->parts[0].effect->pos = bomb->player_pos;
    }
    if (frame >= M_FIRST_THROW && frame < knives->throw_end) {
        const int32_t period = knives->count / 2;
        for (int32_t i = 0; i < knives->count; i++) {
            if (!Bomb_HasTickedTo(bomb, i % period * 2 + M_FIRST_THROW)) {
                continue;
            }
            if (bomb->parts[i].state != BOMB_PART_FREE) {
                return;
            }
            M_Throw(bomb, knives, i);
        }
        Sound_PlayEffect(SOUND_EFFECT_POWER_1);
        if (!knives->last_word) {
            ScreenEffect_Shake(120, 4, 1);
        }
    }
    for (int32_t i = 0; i < knives->count; i++) {
        if (bomb->parts[i].state != BOMB_PART_FREE) {
            M_Move(bomb, knives, i);
        }
    }
}

static void M_Start(BOMB *const bomb)
{
    bomb->speed_scale = M_SLOW;
    bomb->parts[0].effect =
        EffectPool_Spawn(EFFECT_SPARK, bomb->player_pos, 1, COLOR_WHITE);
    Sound_PlayEffect(SOUND_EFFECT_POWER_0);
}

// Throws a ring of 96 knives that spin, then fly at the homing target.
static void M_UpdateBomb(BOMB *const bomb)
{
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 250, 290);
        M_Start(bomb);
    }
    M_Update(bomb, &m_BombKnives);
}

// Throws 128 knives, in two rings of 64, that burst in rings as they aim.
static void M_UpdateLastWord(BOMB *const bomb)
{
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 320, 350);
        M_Start(bomb);
        ScreenEffect_Shake(50, 4, 1);
    }
    M_Update(bomb, &m_LastWordKnives);
}

// Draws the first 96 knives, turned along their angles.
static void M_Draw(
    BOMB *const bomb, const M_KNIVES *const knives, const ANM_DRAW *const draw)
{
    Bomb_Tint(bomb, knives->tint);
    for (int32_t i = 0; i < M_DRAWN_KNIFE_COUNT; i++) {
        BOMB_PART *const knife = &bomb->parts[i];
        if (knife->state == BOMB_PART_FREE) {
            continue;
        }
        ANM_VM *const vm = &knife->vms[0];
        Bomb_Turn(vm, knife->angle);
        vm->pos = knife->pos;
        vm->pos.x += g_Playfield->area.x;
        vm->pos.y += g_Playfield->area.y;
        vm->pos.z = 0.0f;
        Anm_Draw(vm, draw);
    }
}

static void M_DrawBomb(BOMB *const bomb, const ANM_DRAW *const draw)
{
    M_Draw(bomb, &m_BombKnives, draw);
}

static void M_DrawLastWord(BOMB *const bomb, const ANM_DRAW *const draw)
{
    M_Draw(bomb, &m_LastWordKnives, draw);
}

const BOMB_STRATEGY g_BombSakuya = {
    .bomb = {
        .update = M_UpdateBomb,
        .draw = M_DrawBomb,
        .name = STRING_BOMB_SAKUYA,
    },
    .last_word = {
        .update = M_UpdateLastWord,
        .draw = M_DrawLastWord,
        .name = STRING_BOMB_SAKUYA_LAST_WORD,
        .banner_sprite = 1,
    },
    .face = 0,
};
