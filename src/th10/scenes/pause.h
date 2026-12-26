#pragma once

#include "th10/scene.h"

// Runs the pause menu over frozen gameplay, at full speed: resume, return
// to the title and retry, each but resume behind a question that starts
// on no. Resuming gives the game back its speed.

// Runs the pause menu at calc priority 9, with no draw priority: its
// sprites draw on layer 15, over a darkened copy of the play area.
extern const SCENE_STRATEGY g_ScenePause;
