#pragma once

#include "th10/scene.h"

// Runs the game over over frozen gameplay: the score entry, then continue,
// save replay and return to the title.

// Runs the menu at calc priority 1, with its sprites on layer 15, anew at
// every opening. Opens the score entry and the replay save over itself.
extern const SCENE_STRATEGY g_SceneGameOver;
