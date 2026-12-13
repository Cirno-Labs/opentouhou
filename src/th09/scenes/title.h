#pragma once

#include "th09/scene.h"

#include <stdint.h>

// Runs the title and its menu: the original's main menu states. The
// selects and the options are pushed over it. It plays no demo yet: idle,
// it only steps to the next one.

// Counts the demo replays.
#define TITLE_DEMO_COUNT 3

// Runs the title at calc priority 4 and draw priority 3. The original
// loads the title on a second thread behind a loading screen; the port
// loads it at once.
extern const SCENE_STRATEGY g_SceneTitle;

// Returns whether the title rests at the title menu, ready for input.
bool Title_IsIdle(void);
