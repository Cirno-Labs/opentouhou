#pragma once

#include "th01/scene.h"

// Inserts the run's score into the high scores and edits its name, after
// Game Over or on the ending's results screen; then returns to Game Over,
// or fades to black and ends the run after the ending. Completion queues a
// save; the program drains it at the tick end.
extern const SCENE_STRATEGY g_SceneNameEntry;

// Applies one already-sensed source input, in direction/shot/strike order.
// Returns true for Enter. Exposed for exhaustive grid and input checks.
bool NameEntry_OnInput(void);
