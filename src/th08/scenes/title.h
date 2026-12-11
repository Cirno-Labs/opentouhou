#pragma once

#include "th08/scene.h"

#include <stdint.h>

// Runs the title and its menus: the title menu, the replay menu, the demo
// that starts after 1500 calcs without input, and the info screens of
// newly opened content. The options and the selects are pushed over it.

// Counts the demo replays, which the title plays in turn. Playback reads
// them from stg/replay_files' store, so the program keeps them there
// before the first tick.
#define TITLE_DEMO_COUNT 4

// Runs the title at calc priority 4 and draw priority 3. The title opens
// the replay menu after a replay, and the title menu otherwise. Before
// either, it shows the info screen of each of these that opened since the
// title last came up: the Extra stage, Final A and every team's Extra.
// Each shows for up to 6000 calcs, which shoot, bomb or confirm cut short
// from the 180th.
//
// The original loads the title on a second thread behind a loading
// screen. The port loads it at once.
//
// The replay menu asks for a scan of the replay directory (th08/saves.h)
// as it opens, which runs after that tick. The menu shows the files of
// the previous scan until then.
extern const SCENE_STRATEGY g_SceneTitle;

// Returns whether the title rests at the title menu, ready for input, or
// at the replay menu.
bool Title_IsIdle(void);

// Returns whether the title shows an info screen, which the original runs
// inside the calc that adds the title.
bool Title_IsSplashing(void);

// Returns the path of demo replay index, from 0 below TITLE_DEMO_COUNT.
const char *Title_GetDemoPath(int32_t index);
