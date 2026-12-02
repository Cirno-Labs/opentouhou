// Implements th07/scene.h: answers the scenes from fake_Scene and records
// the requests there.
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
    if (fake_Scene.follow_requests) {
        fake_Scene.requested = scene;
    }
}

SCENE Scene_Get(void)
{
    return fake_Scene.scene;
}

SCENE Scene_GetPrevious(void)
{
    return fake_Scene.scene;
}

SCENE Scene_GetRequested(void)
{
    return fake_Scene.requested;
}
