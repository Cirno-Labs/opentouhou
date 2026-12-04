#pragma once

#include "th07/scene.h"

// Runs the continue menu over frozen gameplay at calc priority 1 and draw
// priority 16. A continue pops; practice, replays, Extra and Phantasm, used
// up continues and No leave for score entry or the replay menu.
extern const SCENE_STRATEGY g_SceneGameOver;

// Clears the menu, which then keeps its state from one game over to the
// next, as the original's does until the game manager is added again.
void GameOver_Reset(void);
