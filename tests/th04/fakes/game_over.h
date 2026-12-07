#pragma once

#include "th04/scenes/game_over.h"

void FakeGameOver_Reset(void);
void FakeGameOver_FailLoad(bool fail);
void FakeGameOver_FailUpdate(bool fail);
void FakeGameOver_Complete(GAME_OVER_RESULT result, INPUT_FRAME input);
bool FakeGameOver_IsActive(void);
VSYNC_COUNTERS FakeGameOver_GetClock(void);
