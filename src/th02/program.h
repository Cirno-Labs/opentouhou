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

// The original's executable that runs: OP for the menus, MAIN for a run, MAINE
// for the ending and name entry.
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

// Lets ticks sample the live clock and date; only the real entry point calls
// this.
void Program_EnableLiveClock(void);
