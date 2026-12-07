#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/wait.h"

typedef struct {
    FONTS_TEXT blank_row;
} PAUSE_ASSETS;

typedef enum {
    PAUSE_WAIT,
    PAUSE_RESUME,
    PAUSE_QUIT,
} PAUSE_RESULT;

RESULT Pause_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, PAUSE_ASSETS *out);
void Pause_Free(PAUSE_ASSETS *assets, const ALLOCATOR *allocator);

// Borrows assets, the resident clock and the shared input latch until End.
// Requires End before another Begin. Performs no input polling at entry.
void Pause_Begin(
    const PAUSE_ASSETS *assets, WAIT_CLOCK *clock, INPUT_FRAME *input);

// Drains ready work through the next original wait or completion. Uses
// paired release/press observations across each menu delay. Raw release
// polls use Wait_Poll without clearing either counter. Q skips final release
// and text erasure. Retains the result and last input after completion.
// Changes no actors or audio; the parent services resident time throughout.
PAUSE_RESULT Pause_Update(const INPUT_SAMPLE *sample);

// Drops borrows without erasing text or changing input, clocks or audio.
void Pause_End(void);
