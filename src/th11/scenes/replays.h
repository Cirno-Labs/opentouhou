#pragma once

#include "th11/scene.h"

// Runs the replay slot and stage browser over cached user-file metadata.
// Keeps the last launched slot across title and soft reset lifetimes.

extern const SCENE_STRATEGY g_SceneReplays;

// Clears the cold-start last-slot preference.
void Replays_Reset(void);
