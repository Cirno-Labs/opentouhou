#pragma once

// A fake th02/assets/loaders/saves.c: Saves_SaveScores keeps the scores it was
// given and Saves_GetClears reports the clears the test sets.

#include "th02/assets/loaders/saves.h"

typedef struct {
    HIGH_SCORES written;
    HIGH_SCORE_CLEARS clears;
} FAKE_SAVES;

extern FAKE_SAVES fake_Saves;
