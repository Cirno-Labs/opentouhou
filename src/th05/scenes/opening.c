#include "th05/scenes/opening.h"

static RESULT M_Begin(const SCENE from)
{
    return OK;
}

static void M_Update(void)
{
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
};
