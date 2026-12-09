#include "th04/scenes/gameplay.h"

#include "th04/assets/state.h"
#include "th04/gameplay.h"
#include "th04/input.h"
#include "th04/scenes/dialogue.h"
#include "th04/session.h"

static void M_Update(void)
{
    if (!Result_Log(Gameplay_Update(g_InputSample), LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    }
}

static RESULT M_Begin(const SCENE from)
{
    Input_Clear();
    const SESSION *const session = g_Session;
    if (session->demo_prepared) {
        Session_BeginDemo();
    } else if (session->stage == STAGE_EXTRA) {
        Session_BeginExtra(session->character, session->shot);
    } else {
        Session_BeginNormal(session->character, session->shot);
    }
    MUST(Gameplay_Begin(&g_Assets->gameplay));
    Dialogue_Begin(&g_Assets->dialogue);
    M_Update();
    return OK;
}

// Ends MAIN and hands its run to the session when the flow leaves it for
// OP or MAINE; a shutdown leaves MAIN's processes to the program.
static void M_End(const SCENE next)
{
    if (next != SCENE_OPENING && next != SCENE_ENDING) {
        return;
    }
    RUN_STATISTICS statistics = {};
    Gameplay_GetStatistics(&statistics);
    Dialogue_End();
    Gameplay_End();
    if (next == SCENE_OPENING) {
        Session_ReturnToOpening(&statistics);
    } else {
        Session_EndGameplay(&statistics, g_Session->end_sequence);
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
