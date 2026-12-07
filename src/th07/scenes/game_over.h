#pragma once

#include "th07/scene.h"

// Runs the continue menu over frozen gameplay at calc priority 1 and draw
// priority 16. A continue pops; practice, replays, Extra and Phantasm, used
// up continues and No leave for score entry or the replay menu. The menu
// starts anew at every game over.
extern const SCENE_STRATEGY g_SceneGameOver;
