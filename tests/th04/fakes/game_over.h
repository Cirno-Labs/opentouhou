#pragma once

#include "th04/input.h"
#include "th04/scenes/game_over.h"
#include "th04/wait.h"

// What the fake Game Over chooses, as the real one does.
typedef enum {
    GAME_OVER_WAIT,
    GAME_OVER_CONTINUE,
    GAME_OVER_SCORE,
    GAME_OVER_BAD_ENDING,
} GAME_OVER_RESULT;

void FakeGameOver_Reset(void);
void FakeGameOver_FailLoad(bool fail);
void FakeGameOver_FailUpdate(bool fail);
void FakeGameOver_Complete(GAME_OVER_RESULT result, INPUT_FRAME input);
bool FakeGameOver_IsActive(void);
VSYNC_COUNTERS FakeGameOver_GetClock(void);
