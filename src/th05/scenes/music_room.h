#pragma once

#include "th05/scene.h"

// Resets the chosen game, the polygon motion and the keyboard's notes for
// a fresh OP process.
void MusicRoom_BeginProcess(void);
void MusicRoom_EndProcess(void);

// Runs the music room on the shared input latch, then closes.
extern const SCENE_STRATEGY g_SceneMusicRoom;
