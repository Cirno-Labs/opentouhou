#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/player.h"
#include "th095/sound.h"

#define M_SCRIPT_DEATH_PARTICLE 0x122
#define M_SCRIPT_DEATH_BURST 0x123
#define M_DEATH_PARTICLES 32
#define M_DEATH_SPEED 0.25f

#define M_WIDE_BULLET_WIDTH 64.0f
#define M_WIDE_BULLET_SUB 0
#define M_WIDE_BULLET_LIFE 1

// Squared distances from Aya.
#define M_SLOW_DIST_SQ 1024.0
#define M_EASE_DIST_SQ 4096.0
#define M_EASE_DIST_SPAN 3072.0
#define M_SLOWEST_MOVE 0.25
#define M_MOVE_EASE_SPAN 0.75

static void M_RunDeath(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const VEC3 pos = Player_ToScreen(enemy->pos);
    Anm_SpawnAt(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_DEATH_BURST, pos);
    for (int32_t i = 0; i < M_DEATH_PARTICLES; i++) {
        Anm_SpawnAt(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_DEATH_PARTICLE, pos);
    }
    Sound_PlayEffect(SOUND_EFFECT_ENEMY_DEATH_BIG);
    GameTime_SlowDown(M_DEATH_SPEED);
}

static void M_SpawnAtWideBullets(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        const ANM_SPRITE *const sprite = bullet->vm.sprite_data;
        if (bullet->state == BULLET_FREE || sprite == nullptr
            || sprite->width < M_WIDE_BULLET_WIDTH) {
            continue;
        }
        const VEC3 pos = bullet->pos;
        EnemyPool_Spawn(
            M_WIDE_BULLET_SUB, pos, M_WIDE_BULLET_LIFE, 0, 0, false);
    }
}

// The differences, their squares and the eased scale round once each.
static void M_SlowAyaNear(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const double dx = (double)g_Player->pos.x - enemy->pos.x;
    const double dy = (double)g_Player->pos.y - enemy->pos.y;
    const float dist_sq = (float)(dy * dy + dx * dx);
    if (dist_sq < M_SLOW_DIST_SQ) {
        Player_SetMoveScale((float)M_SLOWEST_MOVE);
    } else if (dist_sq < M_EASE_DIST_SQ) {
        const double eased = (dist_sq - M_SLOW_DIST_SQ) / M_EASE_DIST_SPAN;
        Player_SetMoveScale((float)(eased * M_MOVE_EASE_SPAN + M_SLOWEST_MOVE));
    }
    ANM_VM *const vm = Anm_Find(enemy->effects[0]);
    if (vm != nullptr) {
        vm->pos_offset = Player_ToScreen(enemy->pos);
    }
}

const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT] = {
    [ECL_FUNC_DEATH] = { .run = M_RunDeath },
    [ECL_FUNC_WIDE_BULLET_ENEMIES] = { .run = M_SpawnAtWideBullets },
    [ECL_FUNC_SLOW_AYA_NEAR] = { .run = M_SlowAyaNear },
};
