#pragma once

#include "th05/scene.h"

// Starts MAINE: clears the screen, begins its audio and saves, seeds the
// generator from the session and waits 100 frames, then plays the ending
// script after a clear, or enters the score after a Game Over.
extern const SCENE_STRATEGY g_SceneEnding;
