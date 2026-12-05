#pragma once

#include "th06/scene.h"

// Runs a stage: sets it up as it begins, counts the score, the stage's
// calcs and the demo's in its update, opens the pause, the continue menu
// and the stage clear bonus over it, and goes on to the next scene as the
// dialogue ends the stage. Begins again as the next stage, keeping the
// game.
extern const SCENE_STRATEGY g_SceneGameplay;
