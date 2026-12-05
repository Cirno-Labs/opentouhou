#pragma once

// A fake th02/scene.c and shell/scene.c: g_SceneStack shows
// fake_Scene.stack, which the test sets, and every call logs through
// fake.h, with the last event kept in fake_Scene.

#include "th02/scene.h"

// Marks that no event was notified.
#define FAKE_SCENE_NO_EVENT ((SCENE_EVENT) - 1)

typedef struct {
    // What g_SceneStack and Scene_IsOpen show.
    SCENE_STACK stack;
    SCENE_EVENT event;
} FAKE_SCENE;

extern FAKE_SCENE fake_Scene;
