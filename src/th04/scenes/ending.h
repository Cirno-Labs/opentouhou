#pragma once

#include "th04/scene.h"

// Begins MAINE after MAIN has ended: clears input, VRAM and text, starts
// the ending's audio and saves processes, then opens the name entry
// delay or the cutscene that the end sequence asks for. OP ends those
// processes when MAINE returns to it, the program when it quits.
extern const SCENE_STRATEGY g_SceneEnding;
