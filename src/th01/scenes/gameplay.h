#pragma once

#include "th01/scene.h"

// Runs the stages of a run. Starts a new credit as it ends for a Continue.
extern const SCENE_STRATEGY g_SceneGameplay;

// Requests gameplay as it begins, for the next boss stage and a Continue.
extern const SCENE_STRATEGY g_SceneGameplayAgain;
