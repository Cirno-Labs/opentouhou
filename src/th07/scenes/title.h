#pragma once

#include "th07/scene.h"

#include <stdint.h>

// Runs the title and its menus: the title menu, the replay menu, and the
// demo that starts after 900 calcs without input. The options and the
// selects are pushed over it.

// Counts the demo replays, which the title plays in turn. Playback reads
// them from th07/replay's store, so the program keeps them there before
// the first tick.
#define TITLE_DEMO_COUNT 3

// Runs the title at calc priority 3 and draw priority 0. The title opens
// the replay menu after a replay, and the title menu otherwise, as in the
// original. The options and the select, pushed over it, run their calc at
// priority 2, before the title steps the menu (th07/menu.h).
//
// The replay menu asks for a scan of the replay directory
// (th07/saves.h) as it opens, which runs after that tick.
// The menu shows the files of the previous scan until then. When it comes
// back from another scene, the title draws the original's loading screen
// over the last frame of that scene, in the calc that switches.
extern const SCENE_STRATEGY g_SceneTitle;

// Returns whether the title rests at the title menu, ready for input, or
// at the replay menu.
bool Title_IsIdle(void);

// Returns whether the title shows the Phantasm splash, which the original
// runs inside the calc that adds the title. When Phantasm opens, the splash
// shows for 900 calcs, which shoot, bomb or confirm cut short from the
// 120th.
bool Title_IsSplashing(void);

// Returns the path of demo replay index, from 0 below TITLE_DEMO_COUNT.
const char *Title_GetDemoPath(int32_t index);
