#include "th01/scenes/high_scores.h"

#include "th01/assets/state.h"
#include "th01/high_scores.h"
#include "th01/input.h"
#include "th01/name_entry.h"
#include "th01/scenes/ending.h"
#include "th01/session.h"

#include <string.h>

// Name entry after the ending, then its switch back to OP.
static bool m_Ending;
static bool m_Switching;

static void M_BeginGameover(void)
{
    HIGH_SCORE entry = {
        .score = (int32_t)g_Session->score,
        .stage = (int16_t)(g_Session->stage_id + 1),
    };
    strcpy(
        entry.route,
        g_Session->stage_id < 5 //
            ? "社"
            : g_Session->route == SESSION_ROUTE_MAKAI //
                ? "魔"
                : "地");
    const int32_t difficulty = g_Session->settings.difficulty;
    NameEntry_Begin(
        &g_Assets->name_entry, NAME_ENTRY_GAMEOVER, difficulty, &entry);
}

static void M_BeginEnding(void)
{
    const END_RESULT *const result = g_EndResult;
    const int16_t stage = result->route == SESSION_END_MAKAI
        ? SCORE_STAGE_MAKAI_CLEAR
        : SCORE_STAGE_JIGOKU_CLEAR;
    HIGH_SCORE entry = { .stage = stage, .route = "完" };
    memcpy(&entry.score, &result->score, sizeof(entry.score));
    NameEntry_Begin(
        &g_Assets->name_entry, NAME_ENTRY_ENDING, result->difficulty, &entry);
}

static RESULT M_Begin(const SCENE from)
{
    m_Ending = from == SCENE_ENDING;
    m_Switching = false;
    if (m_Ending) {
        M_BeginEnding();
    } else {
        M_BeginGameover();
    }
    return OK;
}

static void M_Update(void)
{
    if (m_Switching) {
        if (Ending_SwitchTick()) {
            Ending_Clear();
            Scene_Notify(SCENE_EVENT_RUN_OVER);
        }
        return;
    }
    if (!NameEntry_Tick(g_InputSample)) {
        return;
    }
    HighScores_SyncSession();
    if (m_Ending) {
        Ending_BeginSwitch();
        m_Switching = true;
    } else {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_Begin,
    .update = M_Update,
};
