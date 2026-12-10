#pragma once

#include "th05/scene.h"

// Runs the selection of four characters over OP's menu with the session's
// clear flags on the shared input latch. Closes when cancelled and starts
// a run on a choice.
extern const SCENE_STRATEGY g_SceneSelect;
