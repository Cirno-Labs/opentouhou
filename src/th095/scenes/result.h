#pragma once

#include "th095/scene.h"

// Runs the result screen after the last photo of a scene of the photo
// game: the run's score, the scene's record, which it saves, and the best
// print.

// Runs the screen at calc priority 5 and draws it at draw priority 27. It
// offers retry, next scene, return and save replay, with the cursor on
// return; next scene is skipped after the last scene of a level, and save
// replay returns. A choice acts 8 frames after it is made, and the record
// file is saved: retry starts the scene again as a restarted run, next
// scene starts the level's next one and return goes back to the title.
extern const SCENE_STRATEGY g_SceneResult;
