#pragma once

#include "th01/scene.h"

// Inserts the run's score into the high scores and edits its name after
// Game Over or the ending's results, then returns to Game Over or fades out
// and ends the run; completion queues a save drained at the tick end.
extern const SCENE_STRATEGY g_SceneNameEntry;

// Applies one sensed input; true for Enter. Exposed for tests.
bool NameEntry_OnInput(void);
