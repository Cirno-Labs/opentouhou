#include "replay/th09/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th09/addresses.h"
#include "th09/side.h"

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
}
