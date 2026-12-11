#pragma once

#include "th05/scene.h"

// Begins OP, then pushes the first-run setup, the logo once and the title in
// turn over itself, so that OP is one process that keeps its audio, scores
// and font across them.
extern const SCENE_STRATEGY g_SceneOpening;
