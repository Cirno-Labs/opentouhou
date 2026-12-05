#include "tests/th03/fakes/scene.h"

#include "tests/th03/fakes/fake.h"

FAKE_SCENE fake_Scene;
const SCENE_STACK *const g_SceneStack = &fake_Scene.stack;

RESULT Scene_Register(void)
{
    Fake_Called("Scene_Register");
    return OK;
}

bool Scene_Update(void)
{
    Fake_Called("Scene_Update");
    return Fake_GetReturn("Scene_Update", true) != 0;
}

void Scene_Notify(const SCENE_EVENT event)
{
    Fake_Called("Scene_Notify");
    fake_Scene.event = event;
}
