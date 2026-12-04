#pragma once

#include "th02/scene.h"

// Shows the high scores, then begins the title again: for 2000 frames from
// the title's menu, for 350 after a demo, which also begins OP as the title
// would.
extern const SCENE_STRATEGY g_SceneScoreBrowse;

// Runs the name entry after a game over or the ending.
extern const SCENE_STRATEGY g_SceneScoreEntry;
