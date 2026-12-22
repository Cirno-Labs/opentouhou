#include "replay/th10/native_state.h"

#include "replay/harness/state.h"
#include "th10/anm.h"
#include "th10/buttons.h"
#include "th10/game_time.h"

#include "stg/random.h"

void Th10Native_Sample(void *const context, uint32_t *const row)
{
    row[TH10_COLUMN_buttons] = g_Buttons->word;
    row[TH10_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH10_COLUMN_rng_seed] = g_Random->seed;
    row[TH10_COLUMN_rng_generated] = (uint32_t)g_Random->generated;
    row[TH10_COLUMN_effect_rng_seed] = g_EffectRandom->seed;
    row[TH10_COLUMN_effect_rng_generated] = (uint32_t)g_EffectRandom->generated;
}
