#pragma once

// A fake th02/scenes/high_scores.c: the score entry completes when the test
// sets fake_Scores.complete, and every recorded clear queues a save.

#include "th02/scenes/high_scores.h"

typedef struct {
    bool complete;
    bool save_section;
} FAKE_SCORES;

extern FAKE_SCORES fake_Scores;
