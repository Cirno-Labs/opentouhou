#pragma once

#include "th07/scene.h"

// Runs a stage through th07/game_manager, keeping the game when it begins
// again as the next stage and starting it again on a retry, with
// th07/scenes/pause, th07/scenes/game_over and th07/scenes/bonus pushed
// over it.
extern const SCENE_STRATEGY g_SceneGameplay;

// Begins gameplay again, as the next stage or as a retry.
extern const SCENE_STRATEGY g_SceneGameplayAgain;
