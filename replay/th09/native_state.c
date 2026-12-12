#include "replay/th09/native_state.h"

#include "replay/harness/state.h"
#include "th09/buttons.h"
#include "th09/game_time.h"

void Th09Native_Sample(void *const context, uint32_t *const row)
{
    row[TH09_COLUMN_p1_buttons] = g_Buttons[SIDE_P1].word;
    row[TH09_COLUMN_p2_buttons] = g_Buttons[SIDE_P2].word;
    row[TH09_COLUMN_shared_buttons] = g_Buttons[SIDE_SHARED].word;
    row[TH09_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
}
