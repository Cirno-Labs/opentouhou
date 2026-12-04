#include "th01/scenes/gameplay.h"

#include "th01/gameplay.h"
#include "th01/program.h"

static RESULT M_Begin(const SCENE from)
{
    Gameplay_Begin(g_Tick->raw, g_Tick->host_tick);
    return OK;
}

static void M_Update(void)
{
    Gameplay_Tick(g_Tick->raw, g_Tick->reference_edge, g_Tick->host_tick);
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
};
