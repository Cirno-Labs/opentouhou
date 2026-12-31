#pragma once

#include "th11/scene.h"

// Runs the selects pushed over the title, and starts the game they choose:
// difficulty, character and partner, and the stage in practice.

// Runs the selects at calc priority 6 and draws the practice stages' rows
// at draw priority 54.
extern const SCENE_STRATEGY g_SceneSelect;
