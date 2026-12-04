#include "th07/scenes/gameplay.h"

#include "th07/game_manager.h"
#include "th07/scenes/game_over.h"
#include "th07/scenes/pause.h"

static RESULT M_Begin(const SCENE from)
{
    if (from != SCENE_GAMEPLAY) {
        g_GameManager.mode.next_stage = false;
        g_GameManager.mode.retry = false;
    }
    Pause_Reset();
    GameOver_Reset();
    return GameManager_Register();
}

// Ends the stage. A retry starts again from stage 1, or from the stage
// being played in a practice and in Extra and Phantasm.
static void M_End(const SCENE to)
{
    GAME_MANAGER *const gm = &g_GameManager;
    gm->mode.next_stage = to == SCENE_NEXT_STAGE;
    gm->mode.retry = to == SCENE_RETRY;
    if (to == SCENE_ENDING) {
        gm->records.play_stats.counts[gm->run.difficulty].clears++;
    }
    GameManager_Remove();
    if (gm->mode.retry) {
        if (!gm->mode.in_practice && gm->run.difficulty < DIFFICULTY_EXTRA) {
            gm->run.stage = 0;
        } else {
            gm->run.stage--;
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
