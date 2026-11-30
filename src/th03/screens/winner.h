#pragma once

// Shows the played winner and caption, then waits for any held input.

#include "th03/assets/selection.h"
#include "th03/assets/winner.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef struct {
    bool caption_ready;
    bool sensed;
    bool complete;
} WINNER_EVENTS;

void Winner_Begin(
    const WINNER_ASSETS *assets, const SELECTION_ASSETS *portraits,
    const SESSION *session, const uint8_t played[2], WAIT_CLOCK *clock);

// Returns caption_ready once before polling input; service it and resume
// Update in the same poll.
WINNER_EVENTS Winner_Update(const INPUT_FRAME *input);
