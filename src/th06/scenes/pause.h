#pragma once

#include "th06/scene.h"

// Runs the pause and continue menus over gameplay at calc priority 1 and
// draw priority 15, ending when neither is open.
extern const SCENE_STRATEGY g_ScenePause;
