#pragma once

#include "th09/scene.h"

#include <stdint.h>

// Runs the title and its menu: the original's main menu states. The
// selects and the options are pushed over it. Idle, it plays the demo
// replays of th09.dat in turn.

// Counts the demo replays.
#define TITLE_DEMO_COUNT 3

// Runs the title at calc priority 4 and draw priority 3. The original
// loads the title on a second thread behind a loading screen; the port
// loads it at once.
extern const SCENE_STRATEGY g_SceneTitle;

// Returns the path of demo index in th09.dat, which the replay files must
// keep for the title to play it.
const char *Title_GetDemoPath(int32_t index);

// Returns whether the title rests at the title menu, ready for input.
bool Title_IsIdle(void);
