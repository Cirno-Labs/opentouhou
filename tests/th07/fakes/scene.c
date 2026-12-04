// Implements th07/scene.h: answers the scene from fake_Scene and records
// the requests and the opened children there.
#include "th07/scene.h"

#include "tests/th07/fakes/fake.h"

FAKE_SCENE fake_Scene;

RESULT Scene_Register(void)
{
    return OK;
}

void Scene_Request(const SCENE scene)
{
    fake_Scene.request_count++;
    fake_Scene.last_request = scene;
}

void Scene_OpenChild(void)
{
    fake_Scene.open_child_count++;
}

SCENE Scene_Get(void)
{
    return fake_Scene.scene;
}
