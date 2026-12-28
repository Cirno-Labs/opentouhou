#include "tests/th04/fakes/scene.h"

FAKE_SCENE fake_Scene;
const SCENE_STACK *const g_SceneStack = &fake_Scene.stack;

void Scene_Notify(const SCENE_EVENT event)
{
    fake_Scene.notifies++;
    fake_Scene.event = event;
}

void Scene_NotifyWith(
    const SCENE_EVENT event, const void *const payload, const size_t size)
{
    Scene_Notify(event);
}

bool Scene_IsOpen(const SCENE scene)
{
    return scene == fake_Scene.top;
}
