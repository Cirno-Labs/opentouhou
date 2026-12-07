#pragma once

// The program: init, assets, the tick around the scenes, and the original
// program a replay records.

#include "th03/assets/loaders/saves.h"
#include "th03/gameplay.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/base/arena.h"
#include "core/host/sdl.h"

// Raised before each emulated VSync; data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

typedef enum {
    PROGRAM_STARTUP,
    PROGRAM_OPENING,
    PROGRAM_MAINL,
    PROGRAM_MAIN,
} PROGRAM_KIND;

// The program that runs now, which the scene driver's enter hook sets.
extern const PROGRAM_KIND *const g_ProgramKind;

extern const GAME_DESC g_GameDesc;

// Starts at the opening without the launcher logo, as the replay's
// reference runs OP without ZUN -3. Takes effect when the scenes start.
void Program_SkipLogo(void);
