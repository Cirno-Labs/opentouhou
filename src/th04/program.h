#pragma once

// Validates the TH04 host and returns at its first physical VSync.
// The opening flow and gameplay are not connected.

#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "shell/game.h"

typedef struct {
    SESSION session;
    INPUT_FRAME input;
    WAIT_CLOCK clock;
    uint32_t random_seed;
    uint8_t random_cursor;
} PROGRAM_VIEW;

extern const GAME_DESC g_GameDesc;

void Program_GetView(PROGRAM_VIEW *out);
