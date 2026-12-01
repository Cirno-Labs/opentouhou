#pragma once

// Shows the played winner and caption, then waits for any held input.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"
#include "th03/input.h"
#include "th03/screens/selection.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"

typedef struct {
    SPRITE_BANK logo;
    SPRITE_BANK final_logo;
    GFX_COLOR palette[2][16];
    FONTS_TEXT messages[9][11][3];
} WINNER_ASSETS;

typedef struct {
    bool caption_ready;
    bool sensed;
    bool complete;
} WINNER_EVENTS;

// Loads winner logos, palettes and fixed-width message blocks.
// External CP932 is decoded and resolved into native text masks here.
RESULT Winner_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    WINNER_ASSETS *out);

void Winner_Begin(
    const WINNER_ASSETS *assets, const SELECTION_ASSETS *portraits,
    const SESSION *session, const uint8_t played[2], WAIT_CLOCK *clock);

// Returns caption_ready once before polling input; service it and resume
// Update in the same poll.
WINNER_EVENTS Winner_Update(const INPUT_FRAME *input);
