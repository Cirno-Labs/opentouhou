#pragma once

#include "th06/scene.h"

// Runs a stage through th06/game_manager, keeping the game when it begins
// again as the next stage, with th06/scenes/pause pushed over it.
extern const SCENE_STRATEGY g_SceneGameplay;

// Begins gameplay again, as the next stage.
extern const SCENE_STRATEGY g_SceneGameplayAgain;
