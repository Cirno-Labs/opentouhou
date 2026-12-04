#pragma once

// A fake th03/scene.c: Scene_Get answers fake_Scene.scene, and every call
// logs through fake.h with its scene kept in fake_Scene. Scene_Update
// answers Fake_Return(Scene_Update, ...), true by default.

#include "th03/scene.h"

typedef struct {
    // What Scene_Get returns.
    SCENE scene;
    SCENE last_request;
    SCENE last_push;
} FAKE_SCENE;

extern FAKE_SCENE fake_Scene;
