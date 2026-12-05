#pragma once

#include "th06/scene.h"

// Runs the pause menu over frozen gameplay at calc priority 1 and draw
// priority 15.
extern const SCENE_STRATEGY g_ScenePause;

// Returns whether the menu has drawn since it opened. The original counts
// the pause as opening until then.
bool Pause_IsDrawn(void);
