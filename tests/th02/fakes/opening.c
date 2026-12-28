#include "th02/scenes/opening.h"

#include "th02/session.h"

static RESULT M_Begin(const SCENE from)
{
    const bool demo = from == SCENE_GAMEPLAY && g_Session->demo_num != 0;
    Scene_Notify(demo ? SCENE_EVENT_OPEN_SCORES : SCENE_EVENT_DONE);
    return OK;
}

static void M_Update(void)
{
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
};
