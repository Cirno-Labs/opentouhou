#pragma once

#include "th05/scene.h"

// Begins OP on a fresh input latch: its score process and text binding.
// Opens the first-run setup, then starts sound and opens the logo when it
// has not been shown, then the title, each when the one before closes.
// Setup, logo and title run as scenes pushed over it, since OP is one
// process that keeps its audio, scores and font across them.
extern const SCENE_STRATEGY g_SceneOpening;
