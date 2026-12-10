#pragma once

#include "th05/scene.h"

// Starts MAINE: clears both pages, text and the palette, begins MAINE's
// audio and saves processes, seeds the generator from the session and waits
// 100 frames, once before every route. Then plays the ending script after a
// clear, or enters the score after a Game Over.
extern const SCENE_STRATEGY g_SceneEnding;
