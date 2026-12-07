#pragma once

#include "th06/scene.h"

#include <stdint.h>

// Names the replay that the demo plays from th06/replay's store.
#define TITLE_DEMO_PATH "data/demo/demo00.rpy"

// Runs the title, its menus and the demo at calc priority 2 and draw
// priority 0. The options and the select, pushed over it, run their calc
// at priority 1, before the title steps the menu (th06/menu.h).
extern const SCENE_STRATEGY g_SceneTitle;

// Returns whether the title waits for its key or for a choice at its title
// menu or replay list.
bool Title_IsIdle(void);
