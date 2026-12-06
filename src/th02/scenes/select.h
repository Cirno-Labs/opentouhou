#pragma once

// The shot type selection pushed over the title, which begins the new
// game's session from the options and then starts the game.

#include "th02/scene.h"

// Runs after the title's start sound and wait, and switches the title to
// gameplay, or to the ending for a session at STAGE_ENDING.
extern const SCENE_STRATEGY g_SceneSelect;
