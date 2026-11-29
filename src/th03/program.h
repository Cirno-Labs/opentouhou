#pragma once

// Hosts the TH03 startup shell. Scene and battle implementations attach to
// the resident session; GetView copies the current startup state.

#include "th03/session.h"

#include "shell/game.h"

typedef struct {
    SESSION session;
    uint64_t ticks;
    uint64_t refreshes;
    bool initialized;
} PROGRAM_VIEW;

extern const GAME_DESC g_GameDesc;

void Program_GetView(PROGRAM_VIEW *out);
