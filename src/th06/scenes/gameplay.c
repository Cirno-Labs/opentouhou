#include "th06/scenes/gameplay.h"

#include "th06/ascii.h"
#include "th06/game_manager.h"
#include "th06/session.h"

static RESULT M_Begin(const SCENE from)
{
    Session_SetStageCleared(from == SCENE_GAMEPLAY);
    MUST(GameManager_Register());
    Ascii_Reset();
    return OK;
}

static void M_End(const SCENE to)
{
    Session_SetStageCleared(to == SCENE_NEXT_STAGE);
    GameManager_Remove();
    Ascii_Reset();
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
