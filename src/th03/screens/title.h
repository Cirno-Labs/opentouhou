#pragma once

// Owns the scrolling title reveal and its fast return fade. Asset loads
// precede the scene; updates resume through the shared reference clock.

#include "th03/screens/opening.h"
#include "th03/session.h"
#include "th03/wait.h"

void Title_Begin(
    const OPENING_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock);

// Starts a return fade without changing the resident's next-entry flag.
void Title_BeginReturn(const OPENING_ASSETS *assets, WAIT_CLOCK *clock);

// Runs until the next wait; returns true when both pages hold the menu
// background and the final palette has been shown.
bool Title_Update(void);
