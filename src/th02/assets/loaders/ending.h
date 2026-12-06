#pragma once

// Loads what the ending draws: its images, titles, labels, reveal masks
// and the story and verdict scripts of both routes.

#include "th02/assets/loaders/pictures.h"
#include "th02/assets/loaders/scripts.h"
#include "th02/display/patterns.h"
#include "th02/display/text.h"

#include "core/gfx/types.h"
#include "core/vfs.h"

#define ENDING_REVEAL_STEPS 3

typedef struct {
    uint16_t rows[ENDING_REVEAL_STEPS][16];
} ENDING_REVEAL_MASKS;

typedef enum {
    ENDING_STORY_BAD,
    ENDING_STORY_GOOD,
    ENDING_STORY_COUNT,
} ENDING_STORY;

typedef struct {
    ENDING_IMAGES images;
    PATTERN_BANK title;
    GFX_COLOR title_palette[16];
    TEXT_GLYPH gaiji[256];
    ENDING_LABELS labels;
    ENDING_REVEAL_MASKS masks;
    ENDING_TEXT_SCRIPT story[ENDING_STORY_COUNT];
    ENDING_TEXT_SCRIPT verdict[ENDING_STORY_COUNT];
} ENDING_ASSETS;

// Loads the ending; a failure leaves out cleared and the allocator group to
// its owner.
RESULT EndingAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);
