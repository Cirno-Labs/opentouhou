#pragma once

#include "th08/scene.h"

// Runs the continue menu over frozen gameplay at calc priority 1 and draw
// priority 20. A continue advances the night a step and pops. In spell
// card practice and in Extra, yes plays the stage again. Practice, replays
// and No leave for score entry or the title, and a game over from the
// eleventh step of the night or on stage 6B ends the game. The menu starts
// anew at every game over.
extern const SCENE_STRATEGY g_SceneGameOver;
