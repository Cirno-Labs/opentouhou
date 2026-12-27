#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/player.h"
#include "th095/screen_effect.h"
#include "th095/sound.h"

#include "core/math/vec.h"
#include "core/math/x87.h"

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

#define M_MARKER_DISTANCE 24.0f
// Where the play area starts on the screen.
#define M_PLAY_AREA_LEFT 128.0f
#define M_PLAY_AREA_TOP 16.0f

#define M_COPY_SCRIPT_VAR 2

#define M_SPEED_VAR 7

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

static void M_PlaceMarkers(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ANM_VM *const first = Anm_Find(enemy->effects[0]);
    if (first == nullptr) {
        return;
    }
    VEC3 ahead = {};
    X87_SinCosScale(enemy->angle, M_MARKER_DISTANCE, &ahead.x, &ahead.y);
    VEC3 pos = Player_ToScreen(Vec3_Add(enemy->pos, ahead));
    pos.x -= M_PLAY_AREA_LEFT;
    pos.y -= M_PLAY_AREA_TOP;
    first->pos_offset = pos;
    first->rotation.z = enemy->angle;
    ANM_VM *const second = Anm_Find(enemy->effects[1]);
    if (second != nullptr) {
        second->pos_offset = pos;
        second->rotation.z = enemy->angle;
    }
}

static void M_CopySprite(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t script =
        enemy->script.state->vars.extra_ints[M_COPY_SCRIPT_VAR];
    const ANM_ID id = Anm_SpawnAt(
        ENEMY_POOL_ANM_SLOT, script, Player_ToScreen(enemy->world_pos));
    ANM_VM *const vm = Anm_Find(id);
    if (vm == nullptr) {
        return;
    }
    Anm_SetSprite(vm, enemy->vm.sprite);
    vm->flip_x = enemy->vm.flip_x;
    vm->flip_y = enemy->vm.flip_y;
    vm->rotation = enemy->vm.rotation;
}

static void M_Shake(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t *const ints = enemy->script.state->vars.ints;
    ScreenEffect_ShakeRamp(ints[0], ints[1], ints[2], ints[3]);
}

static void M_SetSpeed(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    GameTime_SlowDown(enemy->script.state->vars.floats[M_SPEED_VAR]);
}

const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT] = {
    [ECL_FUNC_DEATH] = { .run = M_RunDeath },
    [ECL_FUNC_WIDE_BULLET_ENEMIES] = { .run = M_SpawnAtWideBullets },
    [ECL_FUNC_SLOW_AYA_NEAR] = { .run = M_SlowAyaNear },
    [ECL_FUNC_PLACE_MARKERS] = { .run = M_PlaceMarkers },
    [ECL_FUNC_COPY_SPRITE] = { .run = M_CopySprite },
    [ECL_FUNC_SHAKE] = { .run = M_Shake },
    [ECL_FUNC_SET_SPEED] = { .run = M_SetSpeed },
};
