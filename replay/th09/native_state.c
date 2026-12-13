#include "replay/th09/native_state.h"

#include "replay/harness/state.h"
#include "th09/buttons.h"
#include "th09/game_time.h"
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

void Th09Native_Sample(void *const context, uint32_t *const row)
{
    row[TH09_COLUMN_p1_buttons] = g_Buttons[SIDE_P1].word;
    row[TH09_COLUMN_p2_buttons] = g_Buttons[SIDE_P2].word;
    row[TH09_COLUMN_shared_buttons] = g_Buttons[SIDE_SHARED].word;
    row[TH09_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH09_COLUMN_stage] = 0;
    M_SampleStage(row, TH09_COLUMN_p1_stage_frames, SIDE_P1);
    M_SampleStage(row, TH09_COLUMN_p2_stage_frames, SIDE_P2);
}
