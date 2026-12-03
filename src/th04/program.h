#pragma once

// Runs startup and the main/options menu on the resident sound/VSync epoch.
// Stops with an error on an unconnected selection, score, music or demo
// handoff. Gameplay and the remaining screen routes are not connected.

#include "shell/game.h"

extern const GAME_DESC g_GameDesc;
