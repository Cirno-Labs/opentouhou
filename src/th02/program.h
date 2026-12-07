#pragma once

// The program: init, assets, the tick around the scenes, and the original
// program a replay records.

#include "th02/assets/loaders/font_assets.h"
#include "th02/assets/loaders/saves.h"
#include "th02/scene.h"
#include "th02/session.h"

#include "core/host/sdl.h"

// Raised before each reference VSync; data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

// Names the original's executable that runs: OP for the title and its
// menus, MAIN for a run, MAINE for the ending and its name entry
// (PROGRAM_ENDING).
typedef enum {
    PROGRAM_OPENING,
    PROGRAM_MAIN,
    PROGRAM_ENDING,
} PROGRAM_KIND;

// The program that runs now, which the scene driver's enter hook sets.
extern const PROGRAM_KIND *const g_ProgramKind;

// The game's description; VSync phase survives program handoffs.
extern const GAME_DESC g_GameDesc;

// Reports whether a tick or shutdown failed since initialization.
bool Program_Failed(void);

// Lets each tick sample the live wall clock and local
// date instead of leaving them to the caller. Only the real program's
// entry point calls this; a test, a replay or a capture never does.
void Program_EnableLiveClock(void);
