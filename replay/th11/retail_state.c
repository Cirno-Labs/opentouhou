#include "replay/th11/retail_state.h"

#include "replay/harness/state.h"
#include "replay/th11/addresses.h"
#include "replay/th11/harness.h"

#include <string.h>

// Samples the game's columns, which fields.h lists in a run from stage to
// graze, and which are 0 outside a game.
static void M_SampleGame(uint32_t *const row)
{
    const size_t count = TH11_COLUMN_graze - TH11_COLUMN_stage + 1;
    memset(&row[TH11_COLUMN_stage], 0, count * sizeof(*row));
    const RETAIL_GAME *const game = RETAIL_GAME_PTR;
    if (*RETAIL_MODE_AT != RETAIL_MODE_GAME || game == nullptr) {
        return;
    }
    const RETAIL_GLOBALS *const globals = RETAIL_GLOBALS_AT;
    row[TH11_COLUMN_stage] = (uint32_t)globals->stage;
    row[TH11_COLUMN_frame] = (uint32_t)game->timer.current;
    row[TH11_COLUMN_score] = (uint32_t)globals->score;
    row[TH11_COLUMN_lives] = (uint32_t)globals->lives;
    row[TH11_COLUMN_power] = (uint32_t)globals->power;
    row[TH11_COLUMN_fragments] = (uint32_t)globals->fragments;
    row[TH11_COLUMN_point] = (uint32_t)globals->point;
    row[TH11_COLUMN_gauge] = (uint32_t)globals->gauge;
    row[TH11_COLUMN_graze] = (uint32_t)globals->graze;
}

void Th11Retail_Sample(void *const context, uint32_t *const row)
{
    row[TH11_COLUMN_buttons] = RETAIL_INPUT_AT->word;
    M_SampleGame(row);
    row[TH11_COLUMN_game_speed] = State_F32(*RETAIL_GAME_SPEED_AT);
    row[TH11_COLUMN_rng_seed] = RETAIL_RNG_AT->seed;
    row[TH11_COLUMN_rng_generated] = RETAIL_RNG_AT->generated;
    row[TH11_COLUMN_effect_rng_seed] = RETAIL_EFFECT_RNG_AT->seed;
    row[TH11_COLUMN_effect_rng_generated] = RETAIL_EFFECT_RNG_AT->generated;
}
