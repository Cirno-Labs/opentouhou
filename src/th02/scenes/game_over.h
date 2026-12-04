#pragma once

#include "th02/scene.h"

// Clears the game over state, once at startup.
void GameOver_Init(void);

// Runs the game over over gameplay: the name entry first, then, back from
// it, the continue prompt, which needs a new press, with Down over Up and
// Cancel over confirmation. A continue pops; Extra, three used credits or
// No leave for the title.
extern const SCENE_STRATEGY g_SceneGameOver;
