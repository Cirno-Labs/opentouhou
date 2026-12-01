#pragma once

// Runs the character ending, Staff Roll and verdict before registration.
// Borrows loaded assets and keeps presentation and snow state private.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"
#include "th03/input.h"
#include "th03/screens/cutscene.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"

typedef struct {
    SPRITE_BANK pictures[12];
    GFX_COLOR palette[16];
    FONTS_TEXT names[9];
    FONTS_TEXT ranks[4];
    TEXT_GLYPH digits[10];
    TEXT_GLYPH unit;
} ENDING_ASSETS;

typedef struct {
    bool sensed;
    bool complete;
} ENDING_EVENTS;

// Loads Staff Roll pictures, its palette and resolved verdict labels.
RESULT Ending_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);

void Ending_Begin(
    const ENDING_ASSETS *assets, const CUTSCENE_SCRIPT *story,
    const SESSION *session, WAIT_CLOCK *clock);
ENDING_EVENTS Ending_Update(const INPUT_FRAME *input);
