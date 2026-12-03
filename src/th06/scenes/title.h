#pragma once

#include "th06/scene.h"

// Names the replay that the demo plays from th06/replay's store.
#define TITLE_DEMO_PATH "data/demo/demo00.rpy"

// Runs the title, its menus and the demo at calc priority 2 and draw
// priority 0.
extern const SCENE_STRATEGY g_SceneTitle;

// Runs the title from its replay menu, as after a replay.
extern const SCENE_STRATEGY g_SceneTitleReplays;

// Returns whether the title waits for its key or for a choice at its title
// menu or replay list.
bool Title_IsIdle(void);
