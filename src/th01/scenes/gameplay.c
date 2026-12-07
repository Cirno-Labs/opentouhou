#include "th01/scenes/gameplay.h"

#include "th01/gameplay.h"
#include "th01/pellet_pool.h"
#include "th01/session.h"
#include "th01/wait.h"

static RESULT M_Begin(const SCENE from)
{
    Gameplay_Begin(
        g_SceneStack->event == SCENE_EVENT_CONTINUE, g_InputSample,
        Wait_HostTicks());
    return OK;
}

static void M_Update(void)
{
    Gameplay_Update(g_InputSample, Wait_HostTicks());
}

static void M_End(const SCENE next)
{
    if (g_SceneStack->event == SCENE_EVENT_CONTINUE) {
        Session_Restart(g_PelletPool->speed);
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
