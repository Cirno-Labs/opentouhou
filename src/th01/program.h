#pragma once

// The program: init, assets, the tick around the scenes, and the view a
// replay copies.

#include "th01/input.h"
#include "th01/scene.h"

#include "shell/game.h"

// Raised on each reference VSync, before the frame runs; data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

// Raised when a new run starts from the opening, after its session begins;
// data is nullptr.
#define PROGRAM_EVENT_START "program/start"

// The host tick the scenes run in.
typedef struct {
    const INPUT_SAMPLE *raw;
    uint64_t host_tick;
    // A reference VSync falls in this tick.
    bool reference_edge;
    // A key latched since the opening last cleared the key buffer.
    bool intro_pressed;
} PROGRAM_TICK;

typedef struct {
    // The top scene.
    SCENE scene;
    // The original's program: 1 ZUNSOFT, 2 OP, 3 REIIDEN, 4 FUUIN.
    int32_t program;
    // Gameplay runs, with no score registration over it.
    bool playing;
} PROGRAM_VIEW;

extern const PROGRAM_TICK *const g_Tick;

// Describes the TH01 native game to shell/game.
extern const GAME_DESC g_GameDesc;

// Drops the latched key, as the opening clears the key buffer.
void Program_ClearIntro(void);

// Copies the state replays observe, the one place they read the program's
// own state from.
void Program_GetView(PROGRAM_VIEW *out);
