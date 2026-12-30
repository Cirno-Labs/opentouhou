#include "replay/th11/native_state.h"

#include "replay/harness/state.h"
#include "replay/th11/harness.h"
#include "th11/buttons.h"
#include "th11/game_time.h"
#include "th11/random.h"

void Th11Native_Sample(void *const context, uint32_t *const row)
{
    row[TH11_COLUMN_buttons] = g_Buttons->word;
    row[TH11_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH11_COLUMN_rng_seed] = g_Random->seed;
    row[TH11_COLUMN_rng_generated] = g_Random->generated;
    row[TH11_COLUMN_effect_rng_seed] = g_EffectRandom->seed;
    row[TH11_COLUMN_effect_rng_generated] = g_EffectRandom->generated;
}
