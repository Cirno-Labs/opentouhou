#include "replay/th10/native_state.h"

#include "replay/harness/state.h"
#include "th10/buttons.h"
#include "th10/game_time.h"

void Th10Native_Sample(void *const context, uint32_t *const row)
{
    row[TH10_COLUMN_buttons] = g_Buttons->word;
    row[TH10_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
}
