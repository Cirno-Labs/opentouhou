#pragma once

#include "th04/scene.h"

// Begins OP on a fresh input latch, after the return from MAIN or MAINE
// when there was one, with the music room's process. Fades the song when
// it ends for a game, not a demo.
extern const SCENE_STRATEGY g_SceneOpening;
