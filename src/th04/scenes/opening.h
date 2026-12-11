#pragma once

#include "th04/scene.h"

// Begins OP, after MAIN or MAINE ending MAINE's processes, then pushes the
// first-run setup, the logo once and the title in turn over itself, in one
// process. Fades the song when it ends for a game, not a demo.
extern const SCENE_STRATEGY g_SceneOpening;
