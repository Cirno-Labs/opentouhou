#pragma once

// The program: init, assets, the tick around the scenes, and the view a
// replay copies.

#include "th03/assets/loaders/saves.h"
#include "th03/gameplay.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/base/arena.h"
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
    SESSION session;
    HIGH_SCORES scores;
    WAIT_CLOCK clock;
    // The title began since the opening process; a return resumes its menu.
    bool title_started;
    bool save_scores;
} PROGRAM_RUN;

// Holds what the scenes share.
typedef struct {
    PROGRAM_RUN run;
} PROGRAM_SHARED;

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

extern PROGRAM_SHARED g_Program;

extern const GAME_DESC g_GameDesc;

// Starts the original program the current scene runs in when it differs
// from from's: resets the clock and the kept input.
void Program_Enter(SCENE from);

void Program_GetView(PROGRAM_VIEW *out);
