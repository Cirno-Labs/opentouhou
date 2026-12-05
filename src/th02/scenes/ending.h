#pragma once

// The game-clear ending: story scene, credits and verdict, run in
// sequence, then the score entry.

#include "th02/assets/loaders/pictures.h"
#include "th02/assets/loaders/scripts.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/patterns.h"
#include "th02/display/text.h"
#include "th02/input.h"
#include "th02/scene.h"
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

// Loads the ending; a failure leaves out cleared and the allocator group to
// its owner.
RESULT Ending_LoadAssets(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);

// Runs the ending until it hands over to the score entry.
extern const SCENE_STRATEGY g_SceneEnding;
