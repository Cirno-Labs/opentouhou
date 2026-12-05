#pragma once

// Runs the stages of a run: stage starts, lives, misses, the victory and
// the fade out before each scene switch; pushes pause, route selection, bonus
// and Game Over over itself.

#include "th01/assets/loaders/gameplay.h"
#include "th01/input.h"
#include "th01/session.h"
#include "th01/text.h"
#include "th01/wait.h"

// Borrows loaded assets through Close and allocates only during initialization.
void GameManager_Init(
    const ALLOCATOR *allocator, const GAMEPLAY_ASSETS *assets);

// Restores fresh gameplay defaults without reloading assets or output.
void GameManager_Reset(void);

// Enters gameplay with the session's current credit and runs the stage start
// to its first wait; after the opening menu, call Session_Begin first. With
// keep_music, the music of the previous run plays on, as after a Continue.
void GameManager_Begin(
    bool keep_music, const INPUT_SAMPLE *input, uint64_t host_tick);

// Advances one host tick with raw input. A program switch first fades to
// black over sixteen VSyncs, counters stopped.
void GameManager_Update(const INPUT_SAMPLE *input, uint64_t host_tick);

// Returns the sprites of a boss stage or of an ordinary stage.
const PTN *GameManager_StageSprites(void);

// Copies the score, the bombs and the pellet speed into the session.
void GameManager_SyncSession(void);

// Senses the game input and sets the player hit on the quit key.
void GameManager_Sense(const INPUT_SAMPLE *raw);

// Draws text in the menu font at left and top.
void GameManager_Draw(
    const char *text, int32_t left, int32_t top, uint8_t color,
    GAME_TEXT_WEIGHT weight, bool clear);

// Fades out and begins gameplay again with a new credit.
void GameManager_Continue(void);

// Fades out and returns to the title.
void GameManager_Quit(void);

void GameManager_Close(void);
