#pragma once

#include "th04/scene.h"

// Shows the verdict on the shared input latch. Then opens the
// congratulations after a good ending or an Easy bad one; otherwise fades
// the song and delays name entry after a bad ending or returns to OP.
extern const SCENE_STRATEGY g_SceneVerdict;
