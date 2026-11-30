#pragma once

// Runs the character ending, Staff Roll and verdict before registration.
// Borrows loaded assets and keeps presentation and snow state private.

#include "th03/assets/cutscene.h"
#include "th03/assets/ending.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef struct {
    bool sensed;
    bool complete;
} ENDING_EVENTS;

void Ending_Begin(
    const ENDING_ASSETS *assets, const CUTSCENE_SCRIPT *story,
    const SESSION *session, WAIT_CLOCK *clock);
ENDING_EVENTS Ending_Update(const INPUT_FRAME *input);
