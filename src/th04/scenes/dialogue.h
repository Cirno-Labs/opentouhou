#pragma once

#include "th04/assets/loaders/dialogue.h"
#include "th04/scene.h"

// Starts fresh MAIN dialogue state. Borrows assets until End.
// Requires active Gameplay and text services.
// Performs no input polling or asset I/O.
void Dialogue_Begin(const DIALOGUE_ASSETS *assets);

// Drops the borrowed assets. Call it before Gameplay_End, and before the
// assets, font and arena are released.
void Dialogue_End(void);

// Runs the session's stage dialogue, or its bad-ending dialogue when it is
// the top scene, then closes and resumes gameplay.
extern const SCENE_STRATEGY g_SceneDialogue;
