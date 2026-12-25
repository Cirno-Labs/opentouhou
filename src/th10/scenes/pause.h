#pragma once

#include "th10/scene.h"

// Runs the pause menu over frozen gameplay, at full speed: resume, return
// to the title and retry, each but resume behind a question that starts
// on no. Resuming gives the game back its speed.

// Runs the pause menu at calc priority 9, with no draw priority: its
// sprites draw on layer 15, over a darkened copy of the play area. The
// menu starts anew at every opening; as it closes, the copy and the
// background fade out over the scene that comes next. A replay shows no
// retry and returns at once. The menu button resumes, the quit button
// returns and the retry button retries, without a question.
extern const SCENE_STRATEGY g_ScenePause;
