#pragma once

#include "th10/scene.h"

// Runs the difficulty, character, shot type and practice stage selects,
// pushed over the title, and starts the game they choose.

// Runs the selects at calc priority 6 and draws the practice stages' rows
// at draw priority 3.
extern const SCENE_STRATEGY g_SceneSelect;
