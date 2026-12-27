#include "replay/th095/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th095/addresses.h"

#include <string.h>

// Fills the enemy columns: the count of active enemies and the first one's
// position and main context.
static void M_SampleEnemies(uint32_t *const row)
{
    const RETAIL_ENEMY_MANAGER *const manager = RETAIL_ENEMY_MANAGER_PTR;
    if (manager == nullptr) {
        return;
    }
    uint32_t count = 0;
    for (int32_t i = 0; i < RETAIL_ENEMY_COUNT; i++) {
        const RETAIL_ENEMY *const enemy = &manager->enemies[i];
        if ((enemy->control & 1) == 0) {
            continue;
        }
        if (count == 0) {
            row[TH095_COLUMN_enemy_x] = State_F32(enemy->position.x);
            row[TH095_COLUMN_enemy_y] = State_F32(enemy->position.y);
            row[TH095_COLUMN_enemy_time] = (uint32_t)enemy->main.time.current;
            row[TH095_COLUMN_enemy_sub] = (uint32_t)enemy->main.sub;
        }
        count++;
    }
    row[TH095_COLUMN_enemy_count] = count;
}

// Fills the bullet columns: the count of the bullets in play and the
// first one's position.
static void M_SampleBullets(uint32_t *const row)
{
    const RETAIL_BULLET_MANAGER *const manager = RETAIL_BULLET_MANAGER_PTR;
    if (manager == nullptr) {
        return;
    }
    row[TH095_COLUMN_bullet_count] = (uint32_t)manager->active_count;
    for (int32_t i = 0; i < RETAIL_BULLET_COUNT; i++) {
        const RETAIL_BULLET *const bullet = &manager->bullets[i];
        if (bullet->state != 0) {
            row[TH095_COLUMN_bullet_x] = State_F32(bullet->position.x);
            row[TH095_COLUMN_bullet_y] = State_F32(bullet->position.y);
            return;
        }
    }
}

// Fills the laser columns: the count of the lasers in the list and the
// first one's position, angle and length.
static void M_SampleLasers(uint32_t *const row)
{
    const RETAIL_LASER_MANAGER *const manager = RETAIL_LASER_MANAGER_PTR;
    if (manager == nullptr) {
        return;
    }
    row[TH095_COLUMN_laser_count] = (uint32_t)manager->count;
    const RETAIL_LASER *const laser =
        (const RETAIL_LASER *)(uintptr_t)manager->root.next;
    if (laser != nullptr) {
        row[TH095_COLUMN_laser_x] = State_F32(laser->position.x);
        row[TH095_COLUMN_laser_y] = State_F32(laser->position.y);
        row[TH095_COLUMN_laser_angle] = State_F32(laser->angle);
        row[TH095_COLUMN_laser_length] = State_F32(laser->length);
    }
}

void Th095Retail_Sample(void *const context, uint32_t *const row)
{
    memset(row, 0, TH095_COLUMN_COUNT * sizeof(*row));
    row[TH095_COLUMN_buttons] = RETAIL_INPUT_AT->held;
    const RETAIL_FRONT_END *const front_end = RETAIL_FRONT_END_PTR;
    if (*RETAIL_SCENE_AT == RETAIL_SCENE_FRONT_END && front_end != nullptr) {
        row[TH095_COLUMN_screen] = (uint32_t)front_end->requested_state;
        row[TH095_COLUMN_phase] = (uint32_t)front_end->state;
        row[TH095_COLUMN_cursor] = (uint32_t)front_end->cursor;
    }
    row[TH095_COLUMN_bgm_volume] = (uint32_t)*RETAIL_BGM_VOLUME_AT;
    row[TH095_COLUMN_se_volume] = (uint32_t)*RETAIL_SE_VOLUME_AT;
    row[TH095_COLUMN_frame] = (uint32_t)*RETAIL_FRAME_AT;
    row[TH095_COLUMN_game_speed] = State_F32(*RETAIL_GAME_SPEED_AT);
    row[TH095_COLUMN_rng_seed] = RETAIL_RNG_AT->seed;
    row[TH095_COLUMN_rng_generated] = RETAIL_RNG_AT->generated;
    row[TH095_COLUMN_anm_rng_seed] = RETAIL_ANM_RNG_AT->seed;
    row[TH095_COLUMN_anm_rng_generated] = RETAIL_ANM_RNG_AT->generated;
    const RETAIL_PHOTO_GAME_TASK *const task = RETAIL_PHOTO_GAME_TASK_PTR;
    if (*RETAIL_SCENE_AT != RETAIL_SCENE_PHOTO_GAME || task == nullptr) {
        return;
    }
    row[TH095_COLUMN_stage_frame] = (uint32_t)task->stage_timer.current;
    row[TH095_COLUMN_scene_timer] = (uint32_t)task->completion_timer.current;
    row[TH095_COLUMN_score] = (uint32_t)task->score;
    const uint8_t *const stage = RETAIL_PHOTO_STAGE_PTR;
    if (stage != nullptr) {
        int32_t slot = 0;
        memcpy(&slot, stage + RETAIL_PHOTO_STAGE_SLOT, sizeof(slot));
        const size_t at = RETAIL_PHOTO_STAGE_SLOTS
            + (size_t)slot * RETAIL_PHOTO_STAGE_SLOT_SIZE
            + RETAIL_PHOTO_SLOT_SCORE;
        int32_t score = 0;
        memcpy(&score, stage + at, sizeof(score));
        row[TH095_COLUMN_photo_score] = (uint32_t)score;
    }
    const RETAIL_PLAYER *const player = RETAIL_PLAYER_PTR;
    if (player != nullptr) {
        row[TH095_COLUMN_aya_x] = State_F32(player->position.x);
        row[TH095_COLUMN_aya_y] = State_F32(player->position.y);
        row[TH095_COLUMN_aya_state] = (uint32_t)player->mode;
        row[TH095_COLUMN_aya_aim] = (uint32_t)player->aim;
        row[TH095_COLUMN_aya_timer] =
            (uint32_t)player->completion_timer.current;
        const RETAIL_CAMERA *const photo = &player->camera;
        row[TH095_COLUMN_photo_state] = (uint32_t)photo->mode;
        row[TH095_COLUMN_photo_charge] = State_F32(photo->charge);
        row[TH095_COLUMN_photo_taken] = (uint32_t)photo->photos_taken;
        row[TH095_COLUMN_photo_film] = (uint32_t)photo->photo_index;
        row[TH095_COLUMN_photo_limit] = (uint32_t)photo->photo_limit;
        row[TH095_COLUMN_finder_x] = State_F32(photo->finder.x);
        row[TH095_COLUMN_finder_y] = State_F32(photo->finder.y);
    }
    M_SampleEnemies(row);
    M_SampleBullets(row);
    M_SampleLasers(row);
    const RETAIL_FLOAT3 *const camera = RETAIL_PLAYFIELD_CAMERA_AT;
    row[TH095_COLUMN_camera_x] = State_F32(camera->x);
    row[TH095_COLUMN_camera_y] = State_F32(camera->y);
    row[TH095_COLUMN_camera_z] = State_F32(camera->z);
}
