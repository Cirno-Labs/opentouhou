#pragma once

// Loads what the score view draws: its header sprites, palette and text.

#include "th02/display/patterns.h"
#include "th02/display/text.h"

#include "core/gfx/types.h"
#include "core/vfs.h"

typedef struct {
    PATTERN logo[2];
    GFX_COLOR palette[16];
    TEXT_STRING header;
    TEXT_STRING shot_types[3];
} HIGH_SCORES_ASSETS;

// Loads the score view's header sprites, op_h.rgb palette and text.
RESULT HighScoresAssets_Load(
    VFS *files, const ALLOCATOR *allocator, HIGH_SCORES_ASSETS *out);
