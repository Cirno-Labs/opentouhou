#pragma once

#include "th05/scene.h"

// Starts MAINE: clears both pages, text and the palette, begins MAINE's
// audio and saves processes, seeds the generator from the session and waits
// 100 frames, once before every route. Then enters the score; the score
// route is the only one so far.
extern const SCENE_STRATEGY g_SceneEnding;
