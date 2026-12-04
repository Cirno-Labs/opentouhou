#pragma once

#include "th06/scene.h"

// Runs a stage through th06/game_manager, keeping the game when it begins
// again as the next stage, with th06/scenes/pause, th06/scenes/game_over
// and th06/scenes/bonus pushed over it.
extern const SCENE_STRATEGY g_SceneGameplay;

// Begins gameplay again, as the next stage.
extern const SCENE_STRATEGY g_SceneGameplayAgain;
