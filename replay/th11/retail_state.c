#include "replay/th11/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th11/addresses.h"
#include "replay/th11/harness.h"

void Th11Retail_Sample(void *const context, uint32_t *const row)
{
    row[TH11_COLUMN_buttons] = RETAIL_INPUT_AT->word;
    row[TH11_COLUMN_game_speed] = State_F32(*RETAIL_GAME_SPEED_AT);
    row[TH11_COLUMN_rng_seed] = RETAIL_RNG_AT->seed;
    row[TH11_COLUMN_rng_generated] = RETAIL_RNG_AT->generated;
    row[TH11_COLUMN_effect_rng_seed] = RETAIL_EFFECT_RNG_AT->seed;
    row[TH11_COLUMN_effect_rng_generated] = RETAIL_EFFECT_RNG_AT->generated;
}
