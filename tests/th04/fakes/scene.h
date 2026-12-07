#pragma once

// A fake th04/scene.c and shell/scene.c for the scene glue tests: each
// notify is counted and its event kept in fake_Scene, and Scene_IsOpen
// answers whether a scene is fake_Scene.top.

#include "th04/scene.h"

typedef struct {
    unsigned notifies;
    SCENE_EVENT event;
    SCENE top;
} FAKE_SCENE;

extern FAKE_SCENE fake_Scene;
