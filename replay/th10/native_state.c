#include "replay/th10/native_state.h"

#include "replay/harness/state.h"
#include "th10/anm.h"
#include "th10/buttons.h"
#include "th10/game_time.h"
#include "th10/menu.h"
#include "th10/scene.h"
#include "th10/session.h"
#include "th10/settings.h"

#include "stg/random.h"

// The original's main modes, which the scene column holds.
#define M_MODE_QUIT 3
#define M_MODE_TITLE 4
#define M_MODE_GAME 7

void Th10Native_Sample(void *const context, uint32_t *const row)
{
    row[TH10_COLUMN_buttons] = g_Buttons->word;
    row[TH10_COLUMN_screen] = 0;
    row[TH10_COLUMN_phase] = 0;
    row[TH10_COLUMN_cursor] = 0;
    if (Scene_IsOpen(SCENE_TITLE)) {
        row[TH10_COLUMN_scene] = M_MODE_TITLE;
        row[TH10_COLUMN_screen] = (uint32_t)g_Menu->screen;
        row[TH10_COLUMN_phase] = (uint32_t)g_Menu->phase;
        row[TH10_COLUMN_cursor] = (uint32_t)g_Menu->cursor.selection;
    } else if (Scene_IsOpen(SCENE_GAMEPLAY)) {
        row[TH10_COLUMN_scene] = M_MODE_GAME;
    } else {
        row[TH10_COLUMN_scene] = M_MODE_QUIT;
    }
    row[TH10_COLUMN_character] = (uint32_t)g_Session->run.character;
    row[TH10_COLUMN_shot_type] = (uint32_t)g_Session->run.shot_type;
    row[TH10_COLUMN_difficulty] = (uint32_t)g_Session->run.difficulty;
    row[TH10_COLUMN_hints] = (uint32_t)g_Settings->hints;
    row[TH10_COLUMN_bgm_volume] = (uint32_t)g_Settings->bgm_volume;
    row[TH10_COLUMN_se_volume] = (uint32_t)g_Settings->se_volume;
    row[TH10_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH10_COLUMN_rng_seed] = g_Random->seed;
    row[TH10_COLUMN_rng_generated] = (uint32_t)g_Random->generated;
    row[TH10_COLUMN_effect_rng_seed] = g_EffectRandom->seed;
    row[TH10_COLUMN_effect_rng_generated] = (uint32_t)g_EffectRandom->generated;
}
