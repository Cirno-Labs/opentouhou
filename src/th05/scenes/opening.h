#pragma once

#include "th05/scene.h"

// Holds OP's place at the bottom of the scene stack. Draws nothing and
// stays open until the host quits.
extern const SCENE_STRATEGY g_SceneOpening;
