#pragma once

// Runs the stages of a run: stage starts, lives, misses, the victory and
// the fade out to another program, Continue and boss stages restarting
// within it; pushes pause, route selection, bonus and Game Over over itself.

#include "th01/gameplay_assets.h"
#include "th01/input.h"
#include "th01/session.h"
#include "th01/text.h"
#include "th01/vsync_irq.h"

// Borrows loaded assets through Close and allocates only during initialization.
void GameManager_Init(
    const ALLOCATOR *allocator, const GAMEPLAY_ASSETS *assets);

// Restores fresh gameplay defaults without reloading assets or output.
void GameManager_Reset(void);

// Enters gameplay with the session's current credit and runs the stage start
// to its first wait; after the opening menu, call Session_Begin first.
void GameManager_Begin(const INPUT_SAMPLE *input, uint64_t host_tick);

// Advances one host tick with raw input and the reference VSync edge, which
// a scene that popped in this tick has taken. A program switch first fades
// to black over sixteen VSyncs, counters stopped.
void GameManager_Update(
    const INPUT_SAMPLE *input, bool reference_edge, uint64_t host_tick);

// Returns the sprites of a boss stage or of an ordinary stage.
const PTN *GameManager_StageSprites(void);

// Copies the score, the bombs and the pellet speed into the session.
void GameManager_SyncSession(void);

// Senses the game input and sets the player hit on the quit key.
void GameManager_Sense(const INPUT_SAMPLE *raw);

// Holds the boss defeat under route selection, pushed at once. Returns false
// when the selection closed as it began.
bool GameManager_PushRouteSelect(void);

// Draws text in the menu font at left and top.
void GameManager_Draw(
    const char *text, int32_t left, int32_t top, uint8_t color,
    GAME_TEXT_WEIGHT weight, bool clear);

// The scenes pushed over gameplay hand back with one of these as they pop.

// Goes on with the life after the orb, as the pause menu closes.
void GameManager_Resume(void);

// Goes on with the boss defeat, as route selection closes.
void GameManager_EndRouteSelect(void);

// Goes on to the next stage, or re-executes for a boss stage.
void GameManager_EndBonus(void);

// Fades out and restarts the run with a new credit.
void GameManager_Continue(void);

// Fades out to the opening.
void GameManager_Quit(void);

void GameManager_Close(void);
