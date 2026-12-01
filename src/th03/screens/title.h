#pragma once

// Owns the scrolling title reveal and its fast return fade. Asset loads
// precede the scene; updates resume through the shared reference clock.

#include "th03/session.h"
#include "th03/wait.h"

#include "pc98/zun/pi.h"

void Title_Begin(
    const PI_IMAGE *title, const PI_IMAGE *background, SESSION *session,
    WAIT_CLOCK *clock);

// Starts a return fade without changing the resident's next-entry flag.
void Title_BeginReturn(
    const PI_IMAGE *title, const PI_IMAGE *background, WAIT_CLOCK *clock);

// Runs until the next wait; returns true when both pages hold the menu
// background and the final palette has been shown.
bool Title_Update(void);
