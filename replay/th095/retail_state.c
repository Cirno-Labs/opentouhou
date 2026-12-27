#include "replay/th095/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th095/addresses.h"

void Th095Retail_Sample(void *const context, uint32_t *const row)
{
    row[TH095_COLUMN_buttons] = RETAIL_INPUT_AT->held;
    row[TH095_COLUMN_frame] = (uint32_t)*RETAIL_FRAME_AT;
    row[TH095_COLUMN_game_speed] = State_F32(*RETAIL_GAME_SPEED_AT);
    row[TH095_COLUMN_rng_seed] = RETAIL_RNG_AT->seed;
    row[TH095_COLUMN_rng_generated] = RETAIL_RNG_AT->generated;
    row[TH095_COLUMN_anm_rng_seed] = RETAIL_ANM_RNG_AT->seed;
    row[TH095_COLUMN_anm_rng_generated] = RETAIL_ANM_RNG_AT->generated;
}
