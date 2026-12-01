#pragma once

// Shows the selected rank's scores and qualifying name entry with fades.
// The program owns assets and persistence after the returned save event.

#include "th03/assets/fonts.h"
#include "th03/assets/saves.h"
#include "th03/assets/sprites.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
    SPRITE_BANK ranks[4];
    BFNT alphabet[2];
    FONTS_TEXT characters[10];
    GFX_COLOR palette[16];
} SCORES_ASSETS;

typedef struct {
    bool sensed;
    bool save_scores;
    bool complete;
} SCORES_EVENTS;

// Loads the score-table background, rank pictures and bitmap alphabet.
// Character labels are resolved from authored Unicode while loading.
RESULT Scores_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    SCORES_ASSETS *out);

void Scores_Begin(
    const SCORES_ASSETS *assets, HIGH_SCORES *scores, const SESSION *session,
    WAIT_CLOCK *clock);
SCORES_EVENTS Scores_Update(const INPUT_FRAME *input);
