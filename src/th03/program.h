#pragma once

// Owns scene dispatch and the resident session. GetView copies the
// program observations consumed by replay.

#include "th03/gameplay.h"
#include "th03/input.h"
#include "th03/session.h"

#include "shell/game.h"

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
