#pragma once

#include "th11/frame_timer.h"
#include "th11/scene.h"

// Runs a stage: loads it and its modules, counts its calcs on a float
// timer, and plays its music.

// Holds what the stage scene keeps while it runs.
typedef struct {
    // Counts the stage's calcs.
    FRAME_TIMER timer;
    // Records how the run started, which a retry starts again.
    SCENE_EVENT_START_ARGS start;
    // Marks that a next stage waits for the stage before it to give way.
    bool switching;
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Runs the stage at calc priority 10.
extern const SCENE_STRATEGY g_SceneGameplay;

// Clears what the scene keeps, once as the program starts.
void Gameplay_Reset(void);
