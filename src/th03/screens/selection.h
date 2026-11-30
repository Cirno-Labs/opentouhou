#pragma once

// Owns character selection, serial confirmation fades and page flips.
// Input locks and the curve cycle persist until the opening process resets.

#include "th03/assets/fonts.h"
#include "th03/assets/selection.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef enum {
    SELECTION_STORY,
    SELECTION_VERSUS_CPU,
    SELECTION_TWO_PLAYER,
} SELECTION_KIND;

typedef struct {
    bool sensed;
    bool complete;
    bool cancelled;
} SELECTION_EVENTS;

// Resets opening-process state, including retained input locks and curves.
void Selection_Init(void);
void Selection_Begin(
    const SELECTION_ASSETS *assets, const TEXT_GLYPH gaiji[256],
    SESSION *session, WAIT_CLOCK *clock, SELECTION_KIND kind);
SELECTION_KIND Selection_GetKind(void);
SELECTION_EVENTS Selection_Update(const INPUT_FRAME *input);
