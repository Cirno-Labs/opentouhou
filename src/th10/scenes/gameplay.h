#pragma once

#include "th10/frame_timer.h"
#include "th10/scene.h"

// Runs a stage: loads it and its modules, counts its calcs on a float
// timer, drains faith and plays its music.

// Holds what the stage scene keeps while it runs.
typedef struct {
    // Counts the stage's calcs, as the original's game object's timer.
    FRAME_TIMER timer;
    // Holds how the run started, which a retry starts again.
    SCENE_EVENT_START_ARGS start;
    char replay_path[0x200]; // the replay being played
    // Holds that a next stage waits for the stage before it to give way, as
    // the original's game flag 0x800.
    bool switching;
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Runs the stage at calc priority 10.
extern const SCENE_STRATEGY g_SceneGameplay;

// Clears what the scene keeps, once as the program starts.
void Gameplay_Reset(void);
