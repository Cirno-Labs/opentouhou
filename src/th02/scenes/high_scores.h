#pragma once

#include "th02/scene.h"

// Shows the high scores of every difficulty, then begins the title again:
// for 2000 frames from the title's menu, for 350 after a demo, which also
// begins OP as the title would. Its init loads the high scores.
extern const SCENE_STRATEGY g_SceneHighScores;
