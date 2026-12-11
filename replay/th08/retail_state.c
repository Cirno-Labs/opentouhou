#include "replay/th08/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th08/addresses.h"

void Th08Retail_Sample(void *const context, uint32_t *const row)
{
    row[TH08_COLUMN_buttons] = RETAIL_PLAY_BUTTONS;
    row[TH08_COLUMN_game_speed] = State_F32(RETAIL_APP_AT->game_speed);
    row[TH08_COLUMN_rng_seed] = RETAIL_RNG_AT->seed;
    row[TH08_COLUMN_rng_generated] = (uint32_t)RETAIL_RNG_AT->generated;
}
