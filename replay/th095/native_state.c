#include "replay/th095/native_state.h"

#include "replay/harness/state.h"
#include "th095/buttons.h"
#include "th095/game_time.h"

#include "stg/random.h"

// The port has no text layer and no ANM yet: frame and the ANM's RNG stay
// at the 0 that both ports start them at.
void Th095Native_Sample(void *const context, uint32_t *const row)
{
    row[TH095_COLUMN_buttons] = g_Buttons->word;
    row[TH095_COLUMN_frame] = 0;
    row[TH095_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH095_COLUMN_rng_seed] = g_Random->seed;
    row[TH095_COLUMN_rng_generated] = (uint32_t)g_Random->generated;
    row[TH095_COLUMN_anm_rng_seed] = 0;
    row[TH095_COLUMN_anm_rng_generated] = 0;
}
