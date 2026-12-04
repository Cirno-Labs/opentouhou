#pragma once

// The program: init, assets and the tick around the scenes.

#include "th01/input.h"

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

extern const PROGRAM_TICK *const g_Tick;

// Describes the TH01 native game to shell/game.
extern const GAME_DESC g_GameDesc;

// Drops the latched key, as the opening clears the key buffer.
void Program_ClearIntro(void);
