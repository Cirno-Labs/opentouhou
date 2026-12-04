#include "th07/scenes/gameplay.h"

#include "th07/ascii.h"
#include "th07/game_manager.h"
#include "th07/scenes/game_over.h"
#include "th07/scenes/pause.h"
#include "th07/session.h"

static RESULT M_Begin(const SCENE from)
{
    if (from != SCENE_GAMEPLAY) {
        Session_SetStageCleared(false);
        g_GameManager.mode.retry = false;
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
    GAME_MANAGER *const gm = &g_GameManager;
    Session_SetStageCleared(to == SCENE_NEXT_STAGE);
    gm->mode.retry = to == SCENE_RETRY;
    if (to == SCENE_ENDING) {
        gm->records.play_stats.counts[g_Session->run.difficulty].clears++;
    }
    GameManager_Remove();
    Ascii_Reset();
    if (gm->mode.retry) {
        if (!g_Session->run.in_practice
            && g_Session->run.difficulty < DIFFICULTY_EXTRA) {
            Session_SetStage(0);
        } else {
            Session_SetStage(g_Session->run.stage - 1);
        }
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .end = M_End,
};

static RESULT M_BeginAgain(const SCENE from)
{
    Scene_Request(SCENE_GAMEPLAY);
    return OK;
}

const SCENE_STRATEGY g_SceneGameplayAgain = {
    .begin = M_BeginAgain,
};
