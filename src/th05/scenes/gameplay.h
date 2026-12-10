#pragma once

#include "th05/scene.h"

// Begins MAIN on a fresh input latch: the session's demo, Extra or normal
// run, then gameplay. Ends it for OP and hands the run's statistics to
// the session.
extern const SCENE_STRATEGY g_SceneGameplay;
