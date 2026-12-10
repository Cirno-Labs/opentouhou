#pragma once

// Owns init and the tick around the scenes.
//
// Checks the settings, imports the original options and runs the scenes
// on the host's input. The host refuses to start without the three
// original archives. Nothing is drawn yet: the opening scene holds the
// program open until the host quits.

#include "core/host/sdl.h"

extern const GAME_DESC g_GameDesc;
