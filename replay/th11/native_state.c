#include "replay/th11/native_state.h"

#include "replay/harness/state.h"
#include "replay/th11/harness.h"
#include "th11/buttons.h"
#include "th11/game_time.h"
#include "th11/random.h"
#include "th11/scene.h"
#include "th11/scenes/gameplay.h"
#include "th11/session.h"

#include <string.h>

// Samples the game's columns, which fields.h lists in a run from stage to
// graze, and which are 0 outside a game.
static void M_SampleGame(uint32_t *const row)
{
    const size_t count = TH11_COLUMN_graze - TH11_COLUMN_stage + 1;
    memset(&row[TH11_COLUMN_stage], 0, count * sizeof(*row));
    if (!Scene_IsOpen(SCENE_GAMEPLAY)) {
        return;
    }
    row[TH11_COLUMN_stage] = (uint32_t)g_Session->run.stage;
    row[TH11_COLUMN_frame] = (uint32_t)g_Gameplay->timer.current;
    row[TH11_COLUMN_score] = (uint32_t)g_Session->score.value;
    row[TH11_COLUMN_lives] = (uint32_t)g_Session->player.lives;
    row[TH11_COLUMN_power] = (uint32_t)g_Session->player.power;
    row[TH11_COLUMN_fragments] = (uint32_t)g_Session->player.fragments;
    row[TH11_COLUMN_point] = (uint32_t)g_Session->point.value;
    row[TH11_COLUMN_gauge] = (uint32_t)g_Session->gauge.value;
    row[TH11_COLUMN_graze] = (uint32_t)g_Session->graze;
}

void Th11Native_Sample(void *const context, uint32_t *const row)
{
    row[TH11_COLUMN_buttons] = g_Buttons->word;
    M_SampleGame(row);
    row[TH11_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH11_COLUMN_rng_seed] = g_Random->seed;
    row[TH11_COLUMN_rng_generated] = g_Random->generated;
    row[TH11_COLUMN_effect_rng_seed] = g_EffectRandom->seed;
    row[TH11_COLUMN_effect_rng_generated] = g_EffectRandom->generated;
}
