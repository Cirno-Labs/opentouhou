#pragma once

#include "th04/scenes/high_scores.h"

void FakeScores_Reset(void);
void FakeScores_FailLoad(bool fail);
void FakeScores_FailUpdate(bool fail);
void FakeScores_Complete(void);
bool FakeScores_IsActive(void);
