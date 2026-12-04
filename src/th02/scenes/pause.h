#pragma once

#include "th02/scene.h"

// Clears the pause state, once per MAIN run.
void Pause_Init(void);

// Runs the pause menu over gameplay until it closes; Resume or Quit, with
// a confirmation prompt on Quit.
extern const SCENE_STRATEGY g_ScenePause;
