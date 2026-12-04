// Implements th07/scene.h: answers the scene from fake_Scene and records
// the requests, pushes and pops there.
#include "th07/scene.h"

#include "tests/th07/fakes/fake.h"

FAKE_SCENE fake_Scene;

RESULT Scene_Register(const SCENE_FLOW *const game)
{
    return OK;
}

void Scene_Request(const SCENE scene)
{
    fake_Scene.request_count++;
    fake_Scene.last_request = scene;
}

void Scene_Push(const SCENE scene)
{
    fake_Scene.push_count++;
    fake_Scene.last_push = scene;
}

void Scene_Pop(void)
{
    fake_Scene.pop_count++;
}

SCENE Scene_Get(void)
{
    return fake_Scene.scene;
}
