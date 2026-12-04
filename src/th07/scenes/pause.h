#pragma once

#include "th07/scene.h"

// Runs the pause and continue menus over gameplay at calc priority 1 and
// draw priority 16, ending when neither is open.
extern const SCENE_STRATEGY g_ScenePause;

// Clears both menus, which then keep their state from one opening to the
// next, as the original's do until the game manager is added again.
void Pause_Reset(void);
