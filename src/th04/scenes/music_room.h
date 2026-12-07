#pragma once

#include "th04/scene.h"

// Resets retained track and polygon motion for a fresh OP process.
void MusicRoom_BeginProcess(void);
void MusicRoom_EndProcess(void);

// Runs the music room on the shared input latch, then closes.
extern const SCENE_STRATEGY g_SceneMusicRoom;
