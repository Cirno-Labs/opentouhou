#include "th01/scenes/ending.h"

#include "th01/assets.h"
#include "th01/program.h"

static RESULT M_Init(void)
{
    Ending_Init(&g_Assets->ending);
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    Ending_Begin();
    Ending_Tick(g_Tick->raw, false);
    return OK;
}

static void M_Update(void)
{
    if (Ending_Tick(g_Tick->raw, g_Tick->reference_edge)) {
        Scene_Request(SCENE_SCORE_ENTRY);
    }
}

const SCENE_STRATEGY g_SceneEnding = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
