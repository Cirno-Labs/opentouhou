#include "th06/scenes/gameplay.h"

#include "th06/game_manager.h"
#include "th06/scenes/pause.h"

static RESULT M_Begin(const SCENE from)
{
    g_GameManager.mode.next_stage = from == SCENE_GAMEPLAY;
    return GameManager_Register();
}

static void M_End(const SCENE to)
{
    g_GameManager.mode.next_stage = to == SCENE_NEXT_STAGE;
    GameManager_Remove();
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .end = M_End,
    .child = &g_ScenePause,
};

static RESULT M_BeginAgain(const SCENE from)
{
    Scene_Request(SCENE_GAMEPLAY);
    return OK;
}

const SCENE_STRATEGY g_SceneGameplayAgain = {
    .begin = M_BeginAgain,
};
