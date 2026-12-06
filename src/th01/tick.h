#pragma once

// The host tick the scenes run in, which the program fills.

#include "th01/input.h"

typedef struct {
    const INPUT_SAMPLE *raw;
    uint64_t host_tick;
    // A reference VSync falls in this tick.
    bool reference_edge;
    // A key latched since the opening last cleared the key buffer.
    bool intro_pressed;
} TICK;

extern const TICK *const g_Tick;

// Clears the tick, before the first one.
void Tick_Reset(void);

// Starts the next host tick with the raw input and whether a reference
// VSync falls in it, and latches key_press (none if nullptr) for the
// opening.
void Tick_Begin(
    const INPUT_SAMPLE *raw, const INPUT_BINDING *key_press,
    bool reference_edge);

// Drops the latched key, as the opening clears the key buffer.
void Tick_ClearIntro(void);
