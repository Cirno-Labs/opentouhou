#include "replay/th09/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th09/addresses.h"
#include "th09/side.h"

#include "core/base/utils.h"

#include <string.h>

// The stage columns of a side.
#define M_STAGE_COLUMNS                                                        \
    (TH09_COLUMN_p2_stage_frames - TH09_COLUMN_p1_stage_frames)

// Fills the stage columns from column on with side's stage, or with 0
// while it has none.
static void M_SampleStage(
    uint32_t *const row, const int32_t column, const SIDE_ID side)
{
    const RETAIL_GAME_MANAGER *const manager = RETAIL_GAME_MANAGER_AT;
    const RETAIL_STAGE *const stage = manager->sides[side].stage;
    if (stage == nullptr) {
        memset(&row[column], 0, M_STAGE_COLUMNS * sizeof(*row));
        return;
    }
    row[TH09_COLUMN_stage] = (uint32_t)manager->stage;
    uint32_t *const out = &row[column];
    out[0] = (uint32_t)stage->frames;
    out[1] = (uint32_t)stage->script_time.current;
    out[2] = (uint32_t)stage->script_index;
    out[3] = State_F32(stage->camera_pos[0]);
    out[4] = State_F32(stage->camera_pos[1]);
    out[5] = State_F32(stage->camera_pos[2]);
    out[6] = State_F32(RETAIL_APP_AT->cameras[side].eye[0]);
    out[7] = State_F32(RETAIL_APP_AT->cameras[side].eye[1]);
    out[8] = State_F32(RETAIL_APP_AT->cameras[side].eye[2]);
}

// The bullet columns of a side.
#define M_BULLET_COLUMNS (TH09_COLUMN_p2_bullets - TH09_COLUMN_p1_bullets)

// Counts bullet into out when it is in play, keeping the position of the
// first in slot order as the walk goes down.
static void M_CountBullet(
    uint32_t *const out, const RETAIL_BULLET *const bullet)
{
    if (bullet->state == 0 || bullet->state == 6) {
        return;
    }
    out[0]++;
    out[1] = State_F32(bullet->pos[0]);
    out[2] = State_F32(bullet->pos[1]);
}

// Fills the bullet columns from column on with the bullets in play of
// side and the position of the first in slot order, or with 0 while the
// side has no bullets.
static void M_SampleBullets(
    uint32_t *const row, const int32_t column, const SIDE_ID side)
{
    const RETAIL_BULLET_MANAGER *const manager =
        RETAIL_GAME_MANAGER_AT->sides[side].bullets;
    uint32_t *const out = &row[column];
    memset(out, 0, M_BULLET_COLUMNS * sizeof(*row));
    if (manager == nullptr) {
        return;
    }
    for (int32_t i = (int32_t)ARRAY_SIZE(manager->bullets2) - 1; i >= 0; i--) {
        M_CountBullet(out, &manager->bullets2[i]);
    }
    for (int32_t i = (int32_t)ARRAY_SIZE(manager->bullets) - 1; i >= 0; i--) {
        M_CountBullet(out, &manager->bullets[i]);
    }
}

// The player columns of a side.
#define M_PLAYER_COLUMNS (TH09_COLUMN_p2_player_x - TH09_COLUMN_p1_player_x)

// Fills the player columns from column on with side's player, or with 0
// while it has none.
static void M_SamplePlayer(
    uint32_t *const row, const int32_t column, const SIDE_ID side)
{
    const RETAIL_PLAYER *const player =
        RETAIL_GAME_MANAGER_AT->sides[side].player;
    if (player == nullptr) {
        memset(&row[column], 0, M_PLAYER_COLUMNS * sizeof(*row));
        return;
    }
    uint32_t *const out = &row[column];
    out[0] = State_F32(player->pos[0]);
    out[1] = State_F32(player->pos[1]);
    out[2] = (uint32_t)player->state;
    out[3] = State_F32(player->gauge);
}

// The enemy columns of a side.
#define M_ENEMY_COLUMNS                                                        \
    (TH09_COLUMN_p2_enemy_count - TH09_COLUMN_p1_enemy_count)

// Fills the enemy columns from column on: the count of side's active
// enemies, then where the first two are.
static void M_SampleEnemies(
    uint32_t *const row, const int32_t column, const SIDE_ID side)
{
    uint32_t *const out = &row[column];
    memset(out, 0, M_ENEMY_COLUMNS * sizeof(*row));
    const RETAIL_ENEMY_MANAGER *const enemies =
        RETAIL_GAME_MANAGER_AT->sides[side].enemies;
    if (enemies == nullptr) {
        return;
    }
    for (int32_t i = 0; i < 0x80; i++) {
        const RETAIL_ENEMY *const enemy = &enemies->enemies[i];
        if ((enemy->flags & 1) == 0) {
            continue;
        }
        if (out[0] < 2) {
            out[1 + out[0] * 2] = State_F32(enemy->pos[0]);
            out[2 + out[0] * 2] = State_F32(enemy->pos[1]);
        }
        out[0]++;
    }
}

void Th09Retail_Sample(void *const context, uint32_t *const row)
{
    const RETAIL_PLAYER_INPUT *const inputs = RETAIL_PLAYER_INPUTS_AT;
    row[TH09_COLUMN_p1_buttons] = inputs[SIDE_P1].held;
    row[TH09_COLUMN_p2_buttons] = inputs[SIDE_P2].held;
    row[TH09_COLUMN_shared_buttons] = inputs[SIDE_SHARED].held;
    row[TH09_COLUMN_game_speed] = State_F32(RETAIL_APP_AT->game_speed);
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
