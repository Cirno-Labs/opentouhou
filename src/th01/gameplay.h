#pragma once

// Runs the stages of a run: stage starts, lives, misses, the victory and
// the fade out before each scene switch; pushes pause, route selection,
// bonus and Game Over over itself.

#include "th01/assets/loaders/gameplay.h"
#include "th01/display/draw.h"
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

// Fades out and begins gameplay again with a new credit.
void Gameplay_Continue(void);

// Fades out and returns to the title.
void Gameplay_Quit(void);

// Returns the sprites of a boss stage or of an ordinary stage.
const PTN *Gameplay_StageSprites(void);

// Copies the score, the bombs and the pellet speed into the session.
void Gameplay_SyncSession(void);

// Senses the game input and sets the player hit on the quit key.
void Gameplay_Sense(const INPUT_SAMPLE *raw);

// Draws text in the menu font at left and top.
void Gameplay_Draw(
    const char *text, int32_t left, int32_t top, uint8_t color,
    DRAW_TEXT_WEIGHT weight, bool clear);
