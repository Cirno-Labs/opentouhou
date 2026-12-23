#pragma once

#include "th10/scene.h"

// Runs the game over over frozen gameplay: the score entry, then continue,
// save replay and return to the title.

// Runs the menu at calc priority 1, with its sprites on layer 15, anew at
// every opening. Ok under the result opens the score entry; once that
// closes, the cursor starts on continue when the score entered its list
// and on return to the title when not. Continue plays the stage again, and
// counts a continue after the first stage of the run. Saving a replay is
// not ported: the row logs an error and the menu stays.
extern const SCENE_STRATEGY g_SceneGameOver;
