#pragma once

#include "th07/scene.h"

// Runs the continue menu over frozen gameplay at calc priority 1 and draw
// priority 16, anew at every game over. A continue pops; practice, replays,
// Extra, Phantasm, used up continues and No leave for score entry or replays.
extern const SCENE_STRATEGY g_SceneGameOver;
