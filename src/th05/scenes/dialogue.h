#pragma once

#include "th05/assets/loaders/dialogue.h"
#include "th05/scene.h"

// Starts fresh MAIN dialogue state. Borrows assets until End.
// Requires active Gameplay and text services.
void Dialogue_Begin(const DIALOGUE_ASSETS *assets);

// Drops the borrows before Gameplay_End. Does not erase text.
void Dialogue_End(void);

// Runs the session's stage dialogue up to its next stop, then closes and
// resumes gameplay. The boss's arrival runs the first part and its
// departure the next.
extern const SCENE_STRATEGY g_SceneDialogue;
