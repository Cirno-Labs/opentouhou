#pragma once

#include "th04/scene.h"

// Begins MAINE after MAIN has ended: clears input, VRAM and text, starts its
// audio and saves, then opens the name entry delay or the cutscene. OP ends
// those processes when MAINE returns to it, the program when it quits.
extern const SCENE_STRATEGY g_SceneEnding;
