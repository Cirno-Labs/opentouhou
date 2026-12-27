#pragma once

#include "th095/scene.h"

// Runs the title: title.anm's background, logo and menu rows, and the
// streaks that rise behind them.

// Raised as the title begins, in the calc in which it first runs, before
// the ascii and title elements; data is nullptr.
#define TITLE_EVENT_START "title/start"

// Loads title.anm and title_v.anm and runs the title at calc priority 4.
extern const SCENE_STRATEGY g_SceneTitle;
