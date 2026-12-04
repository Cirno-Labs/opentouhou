#include "th01/scenes/gameplay.h"

#include "th01/gameplay.h"
#include "th01/program.h"

// Score registration runs over gameplay; Continue follows in the tick it
// pops.
static bool m_Scoring;

static RESULT M_Begin(const SCENE from)
{
    m_Scoring = false;
    Gameplay_Begin(g_Tick->raw, g_Tick->host_tick);
    return OK;
}

static void M_Update(void)
{
    if (Scene_GetTop() != SCENE_GAMEPLAY) {
        return;
    }
    if (m_Scoring) {
        m_Scoring = false;
        Gameplay_ResumeAfterScore(g_Tick->raw, g_Tick->host_tick);
        return;
    }
    switch (
        Gameplay_Tick(g_Tick->raw, g_Tick->reference_edge, g_Tick->host_tick)) {
    case GAMEPLAY_REQUEST_NONE:
        break;
    case GAMEPLAY_REQUEST_OPENING:
        Scene_Request(SCENE_TITLE);
        break;
    case GAMEPLAY_REQUEST_SCORE:
        m_Scoring = true;
        Scene_Push(SCENE_SCORE_ENTRY);
        break;
    case GAMEPLAY_REQUEST_ENDING:
        Scene_Request(SCENE_ENDING);
        break;
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
};
