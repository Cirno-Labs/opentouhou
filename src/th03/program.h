#pragma once

// Runs the scenes and keeps the session. GetView copies the program
// state that replays observe.

#include "th03/gameplay.h"
#include "th03/input.h"
#include "th03/session.h"

#include "shell/game.h"

// Raised before each emulated VSync; data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

// Raised on the first tick, after the startup assets load; data is the
// SESSION, which a subscriber may change.
#define PROGRAM_EVENT_START "program/start"

typedef enum {
    PROGRAM_STARTUP,
    PROGRAM_OPENING,
    PROGRAM_MAINL,
    PROGRAM_MAIN,
} PROGRAM_KIND;

typedef struct {
    PROGRAM_KIND program;
    INPUT_FRAME input;
    GAMEPLAY_VIEW battle;
    SETTINGS options;
    uint32_t seed;
    SESSION_MODE mode;
    uint8_t paletted[2];
    uint8_t stage;
    uint8_t lives;
    uint8_t credits;
    uint8_t winner;
    uint16_t count1;
    uint16_t count2;
} PROGRAM_VIEW;

extern const GAME_DESC g_GameDesc;

void Program_GetView(PROGRAM_VIEW *out);
