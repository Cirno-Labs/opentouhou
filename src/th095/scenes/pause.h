#pragma once

#include "th095/scene.h"

// Runs the menus that stop a scene of the photo game: the pause menu that
// the menu button opens, and the failed menu after Aya's hit with the
// next of the labels from sprt/help.txt.

// Runs the menu that its event names at calc priority 5 and draws it at
// draw priority 27. The pause menu offers resume, retry and quit, and the
// menu button resumes too; the failed menu offers retry, quit and save
// replay, which quits. A choice acts 8 frames after it is made, and the
// record file is saved: resume gives the game back its speed, retry
// starts the scene again as a restarted run and quit returns to the title.
extern const SCENE_STRATEGY g_ScenePause;
