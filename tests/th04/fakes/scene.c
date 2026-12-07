#include "tests/th04/fakes/scene.h"

FAKE_SCENE fake_Scene;

void Scene_Notify(const SCENE_EVENT event)
{
    fake_Scene.notifies++;
    fake_Scene.event = event;
}

SCENE Scene_GetTop(void)
{
    return fake_Scene.top;
}
