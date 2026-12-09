#pragma once

#include "th04/scene.h"

// Begins MAIN on a fresh input latch: the session's demo, Extra or normal
// run, then gameplay and its dialogue. Ends them for OP or MAINE and hands
// the run's statistics to the session.
extern const SCENE_STRATEGY g_SceneGameplay;
