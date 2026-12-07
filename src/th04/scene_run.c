#include "th04/scene_run.h"

#include "th04/display/video.h"

SCENE_RUN g_SceneRun;

void SceneRun_ClearVideo(void)
{
    Video_ScrollUp(0);
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        Video_Clear();
    }
    Video_ShowPage(0);
}
