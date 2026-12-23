#pragma once

#include "th10/scene.h"

// Runs the pause menu over frozen gameplay, at full speed: resume, return
// to the title and retry, each but resume behind a question that starts
// on no. Resuming gives the game back its speed.

// Runs the pause menu at calc priority 1, with no draw priority: its
// sprites draw on layer 15. The menu starts anew at every opening. A
// replay shows no retry and returns at once. The menu button resumes, the
// quit button returns and the retry button retries, without a question.
extern const SCENE_STRATEGY g_ScenePause;
