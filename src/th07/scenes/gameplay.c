#include "th07/scenes/gameplay.h"

#include "th07/ascii.h"
#include "th07/game_manager.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/scenes/game_over.h"
#include "th07/scenes/pause.h"
#include "th07/session.h"

static RESULT M_Begin(const SCENE from)
{
    if (from != SCENE_NEXT_STAGE && from != SCENE_RETRY) {
        Session_SetStageCleared(false);
        Session_SetRetried(false);
    }
    Pause_Reset();
    GameOver_Reset();
    MUST(GameManager_Register());
    Ascii_Reset();
    return OK;
}

// Ends the stage. A retry starts again from stage 1, or from the stage
// being played in a practice and in Extra and Phantasm.
static void M_End(const SCENE to)
{
    Session_SetStageCleared(to == SCENE_NEXT_STAGE);
    Session_SetRetried(to == SCENE_RETRY);
    if (to == SCENE_ENDING) {
        Progress_CountClear();
    }
    GameManager_Remove();
    Ascii_Reset();
    if (g_Session->run.retried) {
        if (!g_Session->run.in_practice
            && g_Session->run.difficulty < DIFFICULTY_EXTRA) {
            Session_SetStage(0);
        } else {
            Session_SetStage(g_Session->run.stage - 1);
        }
    }
    if (to == SCENE_TITLE || to == SCENE_TITLE_REPLAYS || to == SCENE_RETRY) {
        Replay_Discard();
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .end = M_End,
};

static RESULT M_BeginAgain(const SCENE from)
{
    Scene_Notify(g_SceneStack->event);
    return OK;
}

const SCENE_STRATEGY g_SceneGameplayAgain = {
    .begin = M_BeginAgain,
};
