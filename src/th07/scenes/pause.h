#pragma once

#include "th07/scene.h"

// Runs the pause menu over frozen gameplay at calc priority 1 and draw
// priority 16.
extern const SCENE_STRATEGY g_ScenePause;

// Clears the menu, which then keeps its state from one opening to the next,
// as the original's does until the game manager is added again.
void Pause_Reset(void);
