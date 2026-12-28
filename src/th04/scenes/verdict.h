#pragma once

#include "th04/scene.h"

// Shows the verdict on the shared input latch, then the congratulations
// after a good ending or an Easy bad one. Otherwise it fades the song and
// returns to OP, or after a bad ending opens the name entry in 100 counts.
extern const SCENE_STRATEGY g_SceneVerdict;
