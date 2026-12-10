#include "tests/th05/fakes/scene.h"

FAKE_SCENE fake_Scene;

void Scene_Notify(const SCENE_EVENT event)
{
    fake_Scene.notifies++;
    fake_Scene.event = event;
}

bool Scene_IsOpen(const SCENE scene)
{
    return scene == fake_Scene.top;
}
