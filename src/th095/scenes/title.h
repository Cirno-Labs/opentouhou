#pragma once

#include "th095/scene.h"

// Runs the title: title.anm's background, logo and menu, the streaks that
// rise behind them, and the menus that open over it.

// Raised as the title begins, in the calc in which it first runs, before
// the ascii and title elements; data is nullptr.
#define TITLE_EVENT_START "title/start"

// Loads title.anm and title_v.anm and runs the title at calc priority 4.
// The option menu, the music room and the help open over it in the calc
// after the menu chose them, and run its screen until they close. The
// select and the replay browser open over it in the calc that picks
// them, and the select after a scene of the photo game in its second.
extern const SCENE_STRATEGY g_SceneTitle;
