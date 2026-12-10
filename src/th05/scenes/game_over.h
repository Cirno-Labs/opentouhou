#pragma once

#include "th05/scene.h"

// Runs the continue screen over MAIN on the shared input latch. On a
// continue, closes and resumes gameplay; otherwise opens MAINE.
extern const SCENE_STRATEGY g_SceneGameOver;
