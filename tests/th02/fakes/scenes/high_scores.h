#pragma once

// A fake th02/scenes/high_scores.c: the score entry completes when the test
// sets fake_Scores.complete, and queues a save when it sets
// fake_Scores.save_section.

#include "th02/scenes/high_scores.h"

typedef struct {
    bool complete;
    bool save_section;
} FAKE_SCORES;

extern FAKE_SCORES fake_Scores;
