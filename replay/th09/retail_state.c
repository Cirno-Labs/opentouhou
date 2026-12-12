#include "replay/th09/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th09/addresses.h"
#include "th09/side.h"

void Th09Retail_Sample(void *const context, uint32_t *const row)
{
    const RETAIL_PLAYER_INPUT *const inputs = RETAIL_PLAYER_INPUTS_AT;
    row[TH09_COLUMN_p1_buttons] = inputs[SIDE_P1].held;
    row[TH09_COLUMN_p2_buttons] = inputs[SIDE_P2].held;
    row[TH09_COLUMN_shared_buttons] = inputs[SIDE_SHARED].held;
    row[TH09_COLUMN_game_speed] = State_F32(RETAIL_APP_AT->game_speed);
}
