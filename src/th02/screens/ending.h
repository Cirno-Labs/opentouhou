#pragma once

// The game-clear ending: story scene, credits and verdict, run in
// sequence.

#include "th02/assets/pictures.h"
#include "th02/assets/scripts.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/patterns.h"
#include "th02/display/text.h"
#include "th02/input.h"
#include "th02/session.h"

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
    GAIJI gaiji;
    ENDING_LABELS labels;
    ENDING_REVEAL_MASKS masks;
    ENDING_TEXT_SCRIPT story[ENDING_STORY_COUNT];
    ENDING_TEXT_SCRIPT verdict[ENDING_STORY_COUNT];
} ENDING_ASSETS;

typedef struct {
    bool complete;
} ENDING_EVENTS;

void Ending_Init(void);

// Starts the ending at stage 127; it unlocks Extra after a clear without
// continues, and the Extra ending needs all normal clears.
void Ending_Begin(
    const ENDING_ASSETS *assets, const SESSION *session, bool extra_unlocked);

// Runs the ending, paced by music progression or counted waits.
ENDING_EVENTS Ending_Update(
    const INPUT_SAMPLE *input, bool music_active, uint16_t measure);

// Loads the ending into the allocator group, which must outlive every
// scene; discard the group on failure.
RESULT Ending_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);
