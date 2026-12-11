#pragma once

#include "th08/scene.h"

// Runs the continue menu over frozen gameplay at calc priority 1 and draw
// priority 20, anew at every game over. A continue advances the night a step
// and pops; practice, replays and No leave for score entry or the title.

// In spell card practice and in Extra, yes plays the stage again. A game over
// from the eleventh step of the night or on stage 6B ends the game.
extern const SCENE_STRATEGY g_SceneGameOver;
