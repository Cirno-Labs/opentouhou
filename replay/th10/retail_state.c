#include "replay/th10/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th10/addresses.h"

#include <string.h>

// Samples the game's columns, which fields.h lists in a run from stage to
// faith_decay, and which are 0 outside a game.
static void M_SampleGame(uint32_t *const row)
{
    const size_t count = TH10_COLUMN_faith_decay - TH10_COLUMN_stage + 1;
    memset(&row[TH10_COLUMN_stage], 0, count * sizeof(*row));
    const RETAIL_GAME *const game = RETAIL_GAME_PTR;
    if (*RETAIL_MODE_AT != RETAIL_MODE_GAME || game == nullptr) {
        return;
    }
    const RETAIL_GLOBALS *const globals = RETAIL_GLOBALS_AT;
    row[TH10_COLUMN_stage] = (uint32_t)globals->stage;
    row[TH10_COLUMN_frame] = (uint32_t)game->timer.current;
    row[TH10_COLUMN_score] = (uint32_t)globals->score;
    row[TH10_COLUMN_lives] = (uint32_t)globals->lives;
    row[TH10_COLUMN_power] = (uint32_t)globals->power;
    row[TH10_COLUMN_continues] = (uint32_t)globals->continues;
    row[TH10_COLUMN_faith] = (uint32_t)globals->faith;
    row[TH10_COLUMN_faith_gauge] = (uint32_t)globals->faith_gauge.current;
    row[TH10_COLUMN_faith_decay] = (uint32_t)globals->faith_decay;
}

void Th10Retail_Sample(void *const context, uint32_t *const row)
{
    row[TH10_COLUMN_buttons] = RETAIL_MENU_INPUT_AT->held;
    row[TH10_COLUMN_scene] = (uint32_t)*RETAIL_MODE_AT;
    row[TH10_COLUMN_screen] = 0;
    row[TH10_COLUMN_phase] = 0;
    row[TH10_COLUMN_cursor] = 0;
    const RETAIL_TITLE *const title =
        *RETAIL_MODE_AT == RETAIL_MODE_TITLE ? RETAIL_TITLE_PTR : nullptr;
    if (title != nullptr) {
        row[TH10_COLUMN_screen] = (uint32_t)title->screen;
        row[TH10_COLUMN_phase] = (uint32_t)title->phase;
        row[TH10_COLUMN_cursor] = (uint32_t)title->selection;
    }
    row[TH10_COLUMN_character] = (uint32_t)RETAIL_GLOBALS_AT->character;
    row[TH10_COLUMN_shot_type] = (uint32_t)RETAIL_GLOBALS_AT->shot_type;
    row[TH10_COLUMN_difficulty] = (uint32_t)RETAIL_GLOBALS_AT->difficulty;
    row[TH10_COLUMN_hints] = *RETAIL_HINTS_AT;
    row[TH10_COLUMN_bgm_volume] = (uint32_t)*RETAIL_BGM_VOLUME_AT;
    row[TH10_COLUMN_se_volume] = (uint32_t)*RETAIL_SE_VOLUME_AT;
    M_SampleGame(row);
    row[TH10_COLUMN_game_speed] = State_F32(*RETAIL_GAME_SPEED_AT);
    row[TH10_COLUMN_rng_seed] = RETAIL_REPLAY_RNG_AT->seed;
    row[TH10_COLUMN_rng_generated] = RETAIL_REPLAY_RNG_AT->generated;
    row[TH10_COLUMN_effect_rng_seed] = RETAIL_EFFECT_RNG_AT->seed;
    row[TH10_COLUMN_effect_rng_generated] = RETAIL_EFFECT_RNG_AT->generated;
}
