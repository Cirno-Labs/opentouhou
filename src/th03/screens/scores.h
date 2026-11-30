#pragma once

// Shows the selected rank's scores and qualifying name entry with fades.
// The program owns assets and persistence after the returned save event.

#include "th03/assets/saves.h"
#include "th03/assets/scores.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef struct {
    bool sensed;
    bool save_scores;
    bool complete;
} SCORES_EVENTS;

void Scores_Begin(
    const SCORES_ASSETS *assets, HIGH_SCORES *scores, const SESSION *session,
    WAIT_CLOCK *clock);
SCORES_EVENTS Scores_Update(const INPUT_FRAME *input);
