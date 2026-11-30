#pragma once

// Owns title waits, menu box transitions and OP's input/seed call order.
// The program handles the returned handoffs and keeps the loaded assets.

#include "th03/assets/opening.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef enum {
    OPENING_NONE,
    OPENING_STORY,
    OPENING_VERSUS,
    OPENING_MUSIC,
    OPENING_SCORES,
    OPENING_DEMO,
} OPENING_ACTION;

typedef struct {
    OPENING_ACTION action;
    uint8_t versus_choice;
    uint8_t music_toggles;
    bool quit;
    bool sensed;
} OPENING_EVENTS;

void Opening_Begin(
    const OPENING_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock);

// Resumes the blocked main-menu iteration after a foreign screen returns.
void Opening_Return(void);
OPENING_EVENTS Opening_Update(const INPUT_FRAME *input, bool music_available);
