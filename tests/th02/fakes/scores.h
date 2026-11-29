#pragma once

// A fake th02/screens/scores.c: Scores_UpdateEntry returns the events the
// test puts in fake_Scores.

#include "th02/screens/scores.h"

typedef struct {
    SCORES_ENTRY_EVENTS entry_events;
} FAKE_SCORES;

extern FAKE_SCORES fake_Scores;
