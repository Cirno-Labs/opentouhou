#pragma once

#include "th095/scene.h"

// Runs the replay browser, pushed over the title: four pages of 20
// replays, the numbered replays and then the user replays, and the replay
// that confirm plays.

// Runs the browser at calc priority 4 and draws its list at draw priority
// 1. Left and right turn the pages and up and down move over the rows,
// both wrapping; confirm on a valid replay plays it, as the select starts
// a scene, and cancel returns to the title menu. The browser opens on the
// replay that it last played. It begins in the title's calc that picks
// it, and its list shows every row empty until it has read the replays.
extern const SCENE_STRATEGY g_SceneReplays;
