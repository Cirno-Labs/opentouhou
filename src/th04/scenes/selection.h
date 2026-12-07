#pragma once

#include "th04/scene.h"

// Runs the selection over OP's menu with the session's clear flags on the
// shared input latch. Closes when cancelled and starts MAIN on a choice.
extern const SCENE_STRATEGY g_SceneSelection;
