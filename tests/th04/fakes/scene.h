#pragma once

// A fake th04/scene.c and core/scene.c for the scene glue tests: each
// notify is counted and its event kept in fake_Scene, and Scene_IsOpen
// answers whether a scene is fake_Scene.top. g_SceneStack shows
// fake_Scene.stack.

#include "th04/scene.h"

typedef struct {
    unsigned notifies;
    SCENE_EVENT event;
    SCENE top;
    SCENE_STACK stack;
} FAKE_SCENE;

extern FAKE_SCENE fake_Scene;
