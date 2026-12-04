#pragma once

#include "th01/gameplay_assets.h"
#include "th01/input.h"
#include "th01/session.h"
#include "th01/vsync_irq.h"

// Borrows loaded assets through Close and allocates only during initialization.
void Gameplay_Init(const ALLOCATOR *allocator, const GAMEPLAY_ASSETS *assets);

// Restores fresh gameplay defaults without reloading assets or output.
void Gameplay_Reset(void);

// Enters gameplay with the session's current credit and runs the stage start
// to its first wait; after the opening menu, call Session_Begin first.
void Gameplay_Begin(const INPUT_SAMPLE *input, uint64_t host_tick);

// Advances one host tick with raw input and the reference VSync edge; after
// score registration, enters Continue in the tick it ends. A program switch
// first fades to black over sixteen VSyncs, counters stopped.
void Gameplay_Tick(
    const INPUT_SAMPLE *input, bool reference_edge, uint64_t host_tick);

void Gameplay_Close(void);
