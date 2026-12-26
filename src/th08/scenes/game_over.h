#pragma once

#include "th08/scene.h"

// Runs the continue menu over frozen gameplay at calc priority 1 and draw
// priority 20, anew at every game over. A continue advances the night a step
// and pops; practice, replays and No leave for score entry or the title.

// In spell card practice and in Extra, yes plays the stage again.
extern const SCENE_STRATEGY g_SceneGameOver;
