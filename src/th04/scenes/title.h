#pragma once

#include "th04/scene.h"

// Reveals the title with the slide, flash and raw-palette fade on the
// shared wait clock, starting OP at the flash outside demos, then runs the
// main menu with OP's input and seed call order. Opens the menu's screens
// over itself and resumes the menu when they close; starts the idle demo
// after its fade.
extern const SCENE_STRATEGY g_SceneTitle;
