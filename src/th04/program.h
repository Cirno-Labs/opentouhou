#pragma once

// Owns application assets and resident sound/VSync service around the scenes.

#include "th04/scene.h"

#include "core/host/sdl.h"

// Raised on each physical edge before the logical VSync counters advance;
// data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

extern const GAME_DESC g_GameDesc;
