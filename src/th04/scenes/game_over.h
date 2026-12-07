#pragma once

#include "th04/scene.h"

// Runs the continue screen over MAIN on the shared input latch. On a
// continue, closes and resumes gameplay; at stage six, prepares the bad
// ending and opens the fade that ends MAIN; otherwise opens MAINE.
extern const SCENE_STRATEGY g_SceneGameOver;
