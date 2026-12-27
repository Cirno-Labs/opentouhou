#pragma once

#include "th095/frame_timer.h"
#include "th095/scene.h"

// Runs a scene of the photo game: counts its calcs on a float timer from
// the calc that the select gives way in.

// Holds what the gameplay scene keeps while it runs.
typedef struct {
    // Counts the scene's calcs, from 1 in the calc that it begins.
    FRAME_TIMER timer;
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Runs the scene at calc priority 6.
extern const SCENE_STRATEGY g_SceneGameplay;
