#pragma once

// A fake th02/scene.c: Scene_Get answers fake_Scene.scene, and every call
// logs through fake.h with its scene kept in fake_Scene.

#include "th02/scene.h"

typedef struct {
    // What Scene_Get returns.
    SCENE scene;
    SCENE last_request;
    SCENE last_push;
    // A scene pushed and not yet popped: Scene_GetTop answers last_push.
    bool pushed;
} FAKE_SCENE;

extern FAKE_SCENE fake_Scene;
