#pragma once

// Owns title waits, menu box transitions and OP's input/seed call order.
// The program handles the returned handoffs and keeps the loaded assets.

#include "th03/assets/fonts.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE title;
    PI_IMAGE background;
    BFNT window;
    TEXT_GLYPH gaiji[256];
    TEXT_GLYPH space;
} OPENING_ASSETS;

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

// Loads title pictures, menu window patterns and resolved text masks.
// The allocator owns all resource storage for the opening's lifetime.
RESULT Opening_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    OPENING_ASSETS *out);

void Opening_Begin(
    const OPENING_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock);

// Resumes the blocked main-menu iteration after a foreign screen returns.
void Opening_Return(void);
OPENING_EVENTS Opening_Update(const INPUT_FRAME *input, bool music_available);
