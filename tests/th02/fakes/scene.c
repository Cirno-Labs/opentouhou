#include "tests/th02/fakes/scene.h"

#include "tests/th02/fakes/fake.h"

FAKE_SCENE fake_Scene;
const SCENE_FLOW g_SceneFlow = {};

RESULT Scene_Init(const SCENE_FLOW *const flow)
{
    Fake_Called("Scene_Init");
    return OK;
}

bool Scene_Update(void)
{
    Fake_Called("Scene_Update");
    return true;
}

void Scene_Push(const SCENE scene)
{
    Fake_Called("Scene_Push");
    fake_Scene.last_push = scene;
    fake_Scene.pushed = true;
}

void Scene_Pop(void)
{
    Fake_Called("Scene_Pop");
    fake_Scene.pushed = false;
}

void Scene_Request(const SCENE scene)
{
    Fake_Called("Scene_Request");
    fake_Scene.last_request = scene;
}

SCENE Scene_Get(void)
{
    Fake_Called("Scene_Get");
    return fake_Scene.scene;
}

SCENE Scene_GetTop(void)
{
    Fake_Called("Scene_GetTop");
    return fake_Scene.pushed ? fake_Scene.last_push : fake_Scene.scene;
}
