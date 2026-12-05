#include "th06/scenes/gameplay.h"

#include "th06/ascii.h"
#include "th06/game_manager.h"
#include "th06/replay.h"
#include "th06/session.h"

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
    Session_SetStageCleared(g_SceneStack->event == SCENE_EVENT_NEXT_STAGE);
    MUST(GameManager_Register());
    Ascii_Reset();
    return OK;
}

static void M_End(const SCENE to)
{
    Session_SetStageCleared(g_SceneStack->event == SCENE_EVENT_NEXT_STAGE);
    GameManager_Remove();
    Ascii_Reset();
    if (to == SCENE_TITLE) {
        Replay_Discard();
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .end = M_End,
};
