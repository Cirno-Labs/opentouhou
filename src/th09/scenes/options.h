#pragma once

#include "th09/scene.h"

// Runs the options and the key config of the two sides, pushed over the
// title.

// Runs the options and the key config.
extern const SCENE_STRATEGY g_SceneOptions;

// Shows the options under the title menu as the title's Option entry is
// chosen, 30 calcs before the title opens them: the original's options run
// their first calc at once, and the title then shows their choices.
void Options_Preview(void);
