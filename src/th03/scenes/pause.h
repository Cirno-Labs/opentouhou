#pragma once

#include "th03/scene.h"

// Clears the pause state, once per battle.
void Pause_Init(void);

// Runs the pause over the battle: release gates, then Q quits and cancel
// resumes; a CPU/CPU battle fades out and quits instead. Either way the
// battle finishes its interrupted iteration.
extern const SCENE_STRATEGY g_ScenePause;
