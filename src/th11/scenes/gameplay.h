#pragma once

#include "th11/scene.h"

// Runs a stage: loads it and its modules, counts its calcs on a float
// timer, and plays its music.

// Runs the stage at calc priority 10.
extern const SCENE_STRATEGY g_SceneGameplay;

// Clears what the scene keeps, once as the program starts.
void Gameplay_Reset(void);
