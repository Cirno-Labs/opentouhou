#include "th02/scenes/logo.h"

static RESULT M_Begin(SCENE)
{
    return OK;
}

static void M_Update(void)
{
    Scene_Notify(SCENE_EVENT_LOGO_END);
}

const SCENE_STRATEGY g_SceneLogo = {
    .begin = M_Begin,
    .update = M_Update,
};
