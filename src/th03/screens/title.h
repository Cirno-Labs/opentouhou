#pragma once

// Owns the scrolling title reveal and its fast return fade. Asset loads
// precede the scene; updates resume through the shared reference clock.

#include "th03/assets/opening.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef enum {
    TITLE_SHIFT,
    TITLE_BACKGROUND_FADE,
    TITLE_PAUSE,
    TITLE_FIRST_FLASH,
    TITLE_PICTURE_WHITE,
    TITLE_PICTURE_NORMAL,
    TITLE_SECOND_FLASH,
    TITLE_FAST_FADE,
    TITLE_COMPLETE,
} TITLE_PHASE;

typedef struct {
    TITLE_PHASE phase;
    uint16_t step;
    uint16_t brightness;
} TITLE_VIEW;

void Title_Begin(
    const OPENING_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock);

// Starts a return fade without changing the resident's next-entry flag.
void Title_BeginReturn(const OPENING_ASSETS *assets, WAIT_CLOCK *clock);
TITLE_VIEW Title_GetView(void);

// Runs until the next wait; returns true when both pages hold the menu
// background and the final palette has been shown.
bool Title_Update(void);
