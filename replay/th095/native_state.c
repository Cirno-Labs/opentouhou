#include "replay/th095/native_state.h"

#include "replay/harness/state.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/menu.h"
#include "th095/settings.h"

#include "stg/random.h"

void Th095Native_Sample(void *const context, uint32_t *const row)
{
    row[TH095_COLUMN_buttons] = g_Buttons->word;
    row[TH095_COLUMN_screen] = (uint32_t)g_Menu->screen;
    row[TH095_COLUMN_phase] = (uint32_t)g_Menu->phase;
    row[TH095_COLUMN_cursor] = (uint32_t)g_Menu->cursor.selection;
    row[TH095_COLUMN_bgm_volume] = (uint32_t)g_Settings->bgm_volume;
    row[TH095_COLUMN_se_volume] = (uint32_t)g_Settings->se_volume;
    row[TH095_COLUMN_frame] = g_AsciiText->update_count;
    row[TH095_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH095_COLUMN_rng_seed] = g_Random->seed;
    row[TH095_COLUMN_rng_generated] = (uint32_t)g_Random->generated;
    row[TH095_COLUMN_anm_rng_seed] = g_EffectRandom->seed;
    row[TH095_COLUMN_anm_rng_generated] = (uint32_t)g_EffectRandom->generated;
}
