#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/effect_pool.h"
#include "th08/enemy/pool.h"
#include "th08/session.h"
#include "th08/sound.h"

#include "core/base/color.h"
#include "stg/timer.h"

#define M_DURATION 120
#define M_PRACTICE_DURATION 40
#define M_INVULNERABLE_FRAMES 200
#define M_RING_FRAMES 90
#define M_PRACTICE_RING_FRAMES 30
#define M_RING_SLOT 4
#define M_COLOR COLOR_ARGB(0xff, 0x40, 0x40, 0xff)
#define M_DIM_FRAMES 60
#define M_DIM COLOR_ARGB(0x80, 0x40, 0x40, 0x40)

// Starts the red ring that widens out from the player.
static void M_StartRing(const VEC3 pos, const bool practice)
{
    EFFECT *const effect =
        EffectPool_SpawnReserved(EFFECT_RING_TIMED, pos, M_RING_SLOT, M_COLOR);
    ANM_VM *const vm = &effect->vm;
    Timer_Set(&vm->interp_time[ANM_INTERP_POS], 0);
    vm->interp_length[ANM_INTERP_POS] =
        practice ? M_PRACTICE_RING_FRAMES : M_RING_FRAMES;
    vm->interp_ease[ANM_INTERP_POS] = ANM_EASE_OUT3;
    vm->move_from = (VEC3) { 8.0f, 64.0f, vm->move_from.z };
    vm->move_to = (VEC3) { 128.0f, 0.0f, vm->move_to.z };
    vm->pos.x = 8.0f;
    vm->pos.y = 64.0f;
    effect->ring.segments = 0x40;
    effect->angle = 0.0f;
    effect->radius = 8.0f;
    effect->ring.width = 15.0f;
    effect->ring.waves = 6.0f;
}

// Holds the player still for 120 frames, 40 in spell card practice, while
// the bosses take no shots.
static void M_Update(BOMB *const bomb)
{
    if (!Bomb_IsStarting(bomb)) {
        return;
    }
    const bool practice = g_Session->run.in_spell_card_practice;
    const int32_t duration = practice ? M_PRACTICE_DURATION : M_DURATION;
    Bomb_SetUp(bomb, duration, M_INVULNERABLE_FRAMES);
    EffectPool_Spawn(EFFECT_SHOCKWAVE, bomb->player_pos, 1, M_COLOR);
    M_StartRing(bomb->player_pos, practice);
    Sound_PlayEffect(SOUND_EFFECT_GUN);
    bomb->speed_scale = 0.0f;
    for (int32_t i = 0; i < ENEMY_BOSS_COUNT; i++) {
        ENEMY *const boss = g_EnemyPool->bosses[i];
        if (boss != nullptr) {
            boss->flags.hit_by_shots = false;
        }
    }
}

// Dims the play area, then lightens it again from frame 60 on.
static void M_Draw(BOMB *const bomb, const ANM_DRAW *const draw)
{
    const int32_t frame = bomb->timer.current;
    if (frame < M_DIM_FRAMES) {
        Bomb_Tint(bomb, M_DIM);
        return;
    }
    const uint32_t shade =
        (uint32_t)((frame - M_DIM_FRAMES) * 0xb0 / M_DIM_FRAMES + 0x40);
    Bomb_Tint(bomb, 0x80000000u | shade << 16 | shade << 8 | shade);
}

const BOMB_HOOKS g_BombDissolve = {
    .update = M_Update,
    .draw = M_Draw,
    .name = STRING_BOMB_DISSOLVE,
};
