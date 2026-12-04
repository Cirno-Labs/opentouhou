#include "th02/scenes/logo.h"

int32_t Logo_GetFrame(void)
{
    return 0;
}

static RESULT M_Begin(SCENE)
{
    Scene_Request(SCENE_TITLE);
    return OK;
}

static void M_Update(void)
{
}

const SCENE_STRATEGY g_SceneLogo = {
    .begin = M_Begin,
    .update = M_Update,
};
