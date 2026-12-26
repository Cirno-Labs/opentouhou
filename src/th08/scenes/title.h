#pragma once

#include "th08/scene.h"

#include <stdint.h>

// Runs the title and its menus: the title menu, the replay menu, the demo
// that starts after 1500 calcs without input, and the info screens of
// newly opened content. The options and the selects are pushed over it.

// Counts the demo replays, which the title plays in turn.
#define TITLE_DEMO_COUNT 4

// Runs the title at calc priority 4 and draw priority 3.
extern const SCENE_STRATEGY g_SceneTitle;

// Returns whether the title rests at the title menu, ready for input, or
// at the replay menu.
bool Title_IsIdle(void);

// Returns whether the title shows an info screen, which the original runs
// inside the calc that adds the title.
bool Title_IsSplashing(void);

// Returns the path of demo replay index, from 0 below TITLE_DEMO_COUNT.
const char *Title_GetDemoPath(int32_t index);
