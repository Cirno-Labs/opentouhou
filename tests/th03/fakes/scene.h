#pragma once

// A fake th03/scene.c and shell/scene.c: g_SceneStack shows
// fake_Scene.stack, and every call logs through fake.h, with the last
// event kept in fake_Scene. Scene_Update answers
// Fake_Return(Scene_Update, ...), true by default.

#include "th03/scene.h"

// Marks that no event was notified.
#define FAKE_SCENE_NO_EVENT ((SCENE_EVENT) - 1)

typedef struct {
    // What g_SceneStack shows.
    SCENE_STACK stack;
    SCENE_EVENT event;
    // The first scene and the hook that Scene_Register was given.
    SCENE first;
    SCENE_ENTER enter;
} FAKE_SCENE;

extern FAKE_SCENE fake_Scene;
