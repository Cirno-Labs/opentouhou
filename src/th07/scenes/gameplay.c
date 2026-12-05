#include "th07/scenes/gameplay.h"

#include "th07/ascii.h"
#include "th07/game_manager.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/scenes/game_over.h"
#include "th07/scenes/pause.h"
#include "th07/session.h"

#include "core/base/assert.h"

// Writes the session and the game manager up for the run that start
// describes.
static void M_Start(const SCENE_EVENT_START_ARGS *const start)
{
    Session_SetReplay(start->kind != SCENE_EVENT_START_GAME);
    Session_SetDemo(start->kind == SCENE_EVENT_START_DEMO);
    if (start->kind == SCENE_EVENT_START_DEMO) {
        GameManager_StartDemo(start->replay_path, start->demo_fade_frame);
    } else if (start->kind == SCENE_EVENT_START_REPLAY) {
        GameManager_SetReplay(start->replay_path);
    }
}

static RESULT M_Begin(const SCENE from)
{
    if (g_SceneStack->payload != nullptr) {
        ASSERT(g_SceneStack->payload_size == sizeof(SCENE_EVENT_START_ARGS));
        M_Start(g_SceneStack->payload);
    }
    const SCENE_EVENT event = g_SceneStack->event;
    if (event != SCENE_EVENT_NEXT_STAGE && event != SCENE_EVENT_RETRY) {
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
    const SCENE_EVENT event = g_SceneStack->event;
    Session_SetStageCleared(event == SCENE_EVENT_NEXT_STAGE);
    Session_SetRetried(event == SCENE_EVENT_RETRY);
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
    if (to == SCENE_TITLE || event == SCENE_EVENT_RETRY) {
        Replay_Discard();
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .end = M_End,
};
