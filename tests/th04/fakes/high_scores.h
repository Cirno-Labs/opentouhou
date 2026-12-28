#pragma once

#include "th04/scenes/high_scores.h"

void FakeHighScores_Reset(void);
void FakeHighScores_FailLoad(bool fail);
void FakeHighScores_FailUpdate(bool fail);
void FakeHighScores_Complete(void);
bool FakeHighScores_IsActive(void);
