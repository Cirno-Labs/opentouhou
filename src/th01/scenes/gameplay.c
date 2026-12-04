#include "th01/scenes/gameplay.h"

#include "th01/game_manager.h"
#include "th01/pellets.h"
#include "th01/program.h"
#include "th01/session.h"

static RESULT M_Begin(const SCENE from)
{
    GameManager_Begin(from == SCENE_CONTINUE, g_Tick->raw, g_Tick->host_tick);
    return OK;
}

static void M_Update(void)
{
    GameManager_Update(g_Tick->raw, g_Tick->host_tick);
}

static void M_End(const SCENE next)
{
    if (next == SCENE_CONTINUE) {
        Session_Continue(g_Pellets->speed);
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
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
