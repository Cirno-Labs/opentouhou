#pragma once

// Runs startup, menus and selection on the resident sound/VSync epoch.
// Stops with an error on an unconnected gameplay, score, music or demo
// handoff. Selection cancellation resumes the suspended main menu.

#include "shell/game.h"

extern const GAME_DESC g_GameDesc;
