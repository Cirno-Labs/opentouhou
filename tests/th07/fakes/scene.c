// Implements th07/scene.h and shell/scene.h: records the events in
// fake_Scene; no scene runs.
#include "th07/scene.h"

#include "tests/th07/fakes/fake.h"

FAKE_SCENE fake_Scene;

const SCENE_STACK *const g_SceneStack = &fake_Scene.stack;

RESULT Scene_Register(void)
{
    return OK;
}

bool Scene_IsStarted(void)
{
    return false;
}

void Scene_NotifyWith(
    const SCENE_EVENT event, const void *const payload, const size_t size)
{
    switch (event) {
    case SCENE_EVENT_RESUME_GAME:
        fake_Scene.pop_count++;
        fake_Scene.paused = false;
        return;
    case SCENE_EVENT_DONE:
        fake_Scene.done_count++;
        return;
    case SCENE_EVENT_PAUSE:
        fake_Scene.paused = true;
        [[fallthrough]];
    case SCENE_EVENT_OPEN_SELECT:
    case SCENE_EVENT_OPEN_OPTIONS:
    case SCENE_EVENT_OUT_OF_LIVES:
    case SCENE_EVENT_STAGE_CLEAR:
        fake_Scene.push_count++;
        fake_Scene.last_push = event;
        return;
    default:
        fake_Scene.request_count++;
        fake_Scene.last_request = event;
        return;
    }
}

void Scene_Notify(const SCENE_EVENT event)
{
    Scene_NotifyWith(event, nullptr, 0);
}

bool Scene_IsOpen(const SCENE scene)
{
    return scene == SCENE_PAUSE && fake_Scene.paused;
}
