#include "replay/th095/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th095/addresses.h"

#include <string.h>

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
    const RETAIL_FLOAT3 *const camera = RETAIL_PLAYFIELD_CAMERA_AT;
    row[TH095_COLUMN_camera_x] = State_F32(camera->x);
    row[TH095_COLUMN_camera_y] = State_F32(camera->y);
    row[TH095_COLUMN_camera_z] = State_F32(camera->z);
}
