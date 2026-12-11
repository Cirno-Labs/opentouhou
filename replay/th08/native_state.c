#include "replay/th08/native_state.h"

#include "replay/harness/state.h"
#include "th08/buttons.h"
#include "th08/game_time.h"

#include "stg/random.h"

void Th08Native_Sample(void *const context, uint32_t *const row)
{
    row[TH08_COLUMN_buttons] = g_Buttons->play_word;
    row[TH08_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH08_COLUMN_rng_seed] = g_Random->seed;
    row[TH08_COLUMN_rng_generated] = (uint32_t)g_Random->generated;
}
