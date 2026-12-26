#pragma once

// Owns application assets and resident sound/VSync service around the scenes.

#include "th04/scene.h"
#include "th04/session.h"

#include "core/host/sdl.h"

// Raised on each physical edge before the logical VSync counters advance;
// data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

// The program that runs now, which the scene driver's enter hook sets.
extern const PROGRAM_KIND *const g_ProgramKind;

extern const GAME_DESC g_GameDesc;
