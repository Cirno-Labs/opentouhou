#pragma once

#include "th11/scene.h"

// Owns music-room animations and per-title navigation state.
// Keeps decoded track metadata outside the simulation lifetime.

extern const SCENE_STRATEGY g_SceneMusicRoom;

// Loads optional musiccmt.txt through the host VFS, outside game ticks.
// Leaves an unavailable cache on reader or format failure.
RESULT MusicRoom_Load(void);
void MusicRoom_Free(void);

// Clears per-title runtime state, retaining loaded metadata.
void MusicRoom_Reset(void);
