#pragma once

#include "th04/scene.h"

// Runs the name entry on the shared input latch. Then, after Extra,
// blacks out the palette and opens the congratulations; after a score
// ending, opens the verdict; otherwise fades the song and returns to OP.
extern const SCENE_STRATEGY g_SceneNameEntry;
