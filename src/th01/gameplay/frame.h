#pragma once

// Starts, runs and ends a run.

#include "th01/assets/loaders/gameplay.h"
#include "th01/input.h"

#include "core/base/memory.h"

// Borrows loaded assets until Shutdown; allocates only during Init.
void Gameplay_Init(const ALLOCATOR *allocator, const GAMEPLAY_ASSETS *assets);

// Restores fresh gameplay defaults without reloading assets or output.
void Gameplay_Reset(void);

// Enters gameplay with the session's current credit and runs the stage start
// to its first wait; after the opening menu, call Session_Begin first. With
// keep_music, the music of the previous run plays on, as after a Continue.
void Gameplay_Begin(
    bool keep_music, const INPUT_SAMPLE *input, uint64_t host_tick);

// Advances one host tick with raw input. A program switch first fades to
// black over sixteen VSyncs, counters stopped.
void Gameplay_Update(const INPUT_SAMPLE *input, uint64_t host_tick);

// Clears the run and leaves the stage.
void Gameplay_Shutdown(void);
