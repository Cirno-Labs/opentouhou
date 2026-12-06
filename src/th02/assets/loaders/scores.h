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
} SCORES_ASSETS;

// Loads the score view's header sprites, op_h.rgb palette and text.
RESULT ScoresAssets_Load(
    VFS *files, const ALLOCATOR *allocator, SCORES_ASSETS *out);
