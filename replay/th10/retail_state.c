#include "replay/th10/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th10/addresses.h"

void Th10Retail_Sample(void *const context, uint32_t *const row)
{
    row[TH10_COLUMN_buttons] = RETAIL_MENU_INPUT_AT->held;
    row[TH10_COLUMN_game_speed] = State_F32(*RETAIL_GAME_SPEED_AT);
    row[TH10_COLUMN_rng_seed] = RETAIL_REPLAY_RNG_AT->seed;
    row[TH10_COLUMN_rng_generated] = RETAIL_REPLAY_RNG_AT->generated;
    row[TH10_COLUMN_effect_rng_seed] = RETAIL_EFFECT_RNG_AT->seed;
    row[TH10_COLUMN_effect_rng_generated] = RETAIL_EFFECT_RNG_AT->generated;
}
