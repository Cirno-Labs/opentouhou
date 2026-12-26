#pragma once

#include "th10/scene.h"

// Runs the replay menu, pushed over the title: the 25 numbered replay
// slots and the stages of the replay picked.

// Runs the menu at calc priority 6 and draws its rows at draw priority 3.
extern const SCENE_STRATEGY g_SceneReplays;
