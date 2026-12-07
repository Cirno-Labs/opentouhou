#include "tests/th01/fakes/scene.h"

#include "tests/th01/fakes/fake.h"

FAKE_SCENE fake_Scene;
const SCENE_STACK *const g_SceneStack = &fake_Scene.stack;

RESULT Scene_Register(const SCENE first, const SCENE_ENTER enter)
{
    Fake_Called("Scene_Register");
    return OK;
}

bool Scene_Update(void)
{
    Fake_Called("Scene_Update");
    return true;
}

void Scene_Shutdown(void)
{
    Fake_Called("Scene_Shutdown");
}

void Scene_Notify(const SCENE_EVENT event)
{
    Fake_Called("Scene_Notify");
    fake_Scene.event = event;
}

void Scene_NotifyWith(
    const SCENE_EVENT event, const void *const payload, const size_t size)
{
    Fake_Called("Scene_NotifyWith");
    fake_Scene.event = event;
}

bool Scene_IsOpen(const SCENE scene)
{
    Fake_Called("Scene_IsOpen");
    for (int32_t i = 0; i < fake_Scene.stack.depth; i++) {
        if (fake_Scene.stack.scenes[i] == scene) {
            return true;
        }
    }
    return false;
}
