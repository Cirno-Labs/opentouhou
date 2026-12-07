#include "th04/scene_run.h"

#include "th04/display/video.h"

SCENE_RUN g_SceneRun;

bool SceneRun_Check(const RESULT result)
{
    if (!IS_OK(g_SceneRun.result)) {
        Result_Ignore(result);
        return false;
    }
    g_SceneRun.result = result;
    return IS_OK(result);
}

void SceneRun_ClearInput(void)
{
    g_SceneRun.input.actions = 0;
    g_SceneRun.input.focus = false;
}

void SceneRun_ClearVideo(void)
{
    Video_ScrollUp(0);
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        Video_Clear();
    }
    Video_ShowPage(0);
}
