#include "replay/th09/native_state.h"

#include "replay/harness/state.h"
#include "th09/bullet_pool.h"
#include "th09/buttons.h"
#include "th09/enemy.h"
#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/session.h"
#include "th09/stage.h"

#include <string.h>

// The stage columns of a side.
#define M_STAGE_COLUMNS                                                        \
    (TH09_COLUMN_p2_stage_frames - TH09_COLUMN_p1_stage_frames)

// Fills the stage columns from column on with side's stage, or with 0
// while it has none.
static void M_SampleStage(
    uint32_t *const row, const int32_t column, const SIDE_ID side)
{
    const STAGE *const stage = &g_Stages[side];
    if (stage->data.script == nullptr) {
        memset(&row[column], 0, M_STAGE_COLUMNS * sizeof(*row));
        return;
    }
    row[TH09_COLUMN_stage] = (uint32_t)g_Session->match.stage;
    uint32_t *const out = &row[column];
    out[0] = (uint32_t)stage->frames;
    out[1] = (uint32_t)stage->script.time.current;
    out[2] = (uint32_t)stage->script.index;
    out[3] = State_F32(stage->camera.pos.x);
    out[4] = State_F32(stage->camera.pos.y);
    out[5] = State_F32(stage->camera.pos.z);
    out[6] = State_F32(stage->camera.current.eye.x);
    out[7] = State_F32(stage->camera.current.eye.y);
    out[8] = State_F32(stage->camera.current.eye.z);
}

// The bullet columns of a side.
#define M_BULLET_COLUMNS (TH09_COLUMN_p2_bullets - TH09_COLUMN_p1_bullets)

// Fills the bullet columns from column on with the bullets in play of
// side and the position of the first in slot order, or with 0 while side
// has no stage, as retail frees its pools with it.
static void M_SampleBullets(
    uint32_t *const row, const int32_t column, const SIDE_ID side)
{
    const BULLET_POOL *const pool = &g_BulletPools[side];
    uint32_t *const out = &row[column];
    memset(out, 0, M_BULLET_COLUMNS * sizeof(*row));
    if (g_Stages[side].data.script == nullptr) {
        return;
    }
    for (int32_t i = BULLET_COUNT - 1; i >= 0; i--) {
        const BULLET *const bullet = &pool->bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        out[0]++;
        out[1] = State_F32(bullet->pos.x);
        out[2] = State_F32(bullet->pos.y);
    }
}

// The player columns of a side.
#define M_PLAYER_COLUMNS (TH09_COLUMN_p2_player_x - TH09_COLUMN_p1_player_x)

// Fills the player columns from column on with side's player, or with 0
// while it has none.
static void M_SamplePlayer(
    uint32_t *const row, const int32_t column, const SIDE_ID side)
{
    const PLAYER *const player = &g_Players[side];
    if (player->shot_type == nullptr) {
        memset(&row[column], 0, M_PLAYER_COLUMNS * sizeof(*row));
        return;
    }
    uint32_t *const out = &row[column];
    out[0] = State_F32(player->pos.x);
    out[1] = State_F32(player->pos.y);
    out[2] = (uint32_t)player->state.value;
    out[3] = State_F32(player->shots.gauge);
}

// The enemy columns of a side.
#define M_ENEMY_COLUMNS                                                        \
    (TH09_COLUMN_p2_enemy_count - TH09_COLUMN_p1_enemy_count)

// Fills the enemy columns from column on: the count of side's active
// enemies, then where the first two are; 0 while side has no stage.
static void M_SampleEnemies(
    uint32_t *const row, const int32_t column, const SIDE_ID side)
{
    uint32_t *const out = &row[column];
    memset(out, 0, M_ENEMY_COLUMNS * sizeof(*row));
    if (g_Stages[side].data.script == nullptr) {
        return;
    }
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        const ENEMY *const enemy = &g_EnemyPools[side].enemies[i];
        if (!enemy->flags.active) {
            continue;
        }
        if (out[0] < 2) {
            out[1 + out[0] * 2] = State_F32(enemy->move.pos.x);
            out[2 + out[0] * 2] = State_F32(enemy->move.pos.y);
        }
        out[0]++;
    }
}

void Th09Native_Sample(void *const context, uint32_t *const row)
{
    // The live words, as retail's columns hold them also during playback.
    row[TH09_COLUMN_p1_buttons] = Buttons_ReadLive(SIDE_P1);
    row[TH09_COLUMN_p2_buttons] = Buttons_ReadLive(SIDE_P2);
    row[TH09_COLUMN_shared_buttons] = Buttons_ReadLive(SIDE_SHARED);
    row[TH09_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH09_COLUMN_stage] = 0;
    M_SampleStage(row, TH09_COLUMN_p1_stage_frames, SIDE_P1);
    M_SampleStage(row, TH09_COLUMN_p2_stage_frames, SIDE_P2);
    M_SamplePlayer(row, TH09_COLUMN_p1_player_x, SIDE_P1);
    M_SamplePlayer(row, TH09_COLUMN_p2_player_x, SIDE_P2);
    M_SampleBullets(row, TH09_COLUMN_p1_bullets, SIDE_P1);
    M_SampleBullets(row, TH09_COLUMN_p2_bullets, SIDE_P2);
    M_SampleEnemies(row, TH09_COLUMN_p1_enemy_count, SIDE_P1);
    M_SampleEnemies(row, TH09_COLUMN_p2_enemy_count, SIDE_P2);
}
