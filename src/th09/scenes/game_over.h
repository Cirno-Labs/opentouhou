#pragma once

#include "th09/scene.h"

// Runs the continue menu over the held match when P1 loses the story. Yes
// continues the round, or in Extra restarts the game; no, a replay and a
// fourth loss leave for the title.

// Runs at calc priority 1 and draw priority 0x22, as the original's ascii.
extern const SCENE_STRATEGY g_SceneGameOver;
