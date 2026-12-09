#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/assets/loaders/sprite_assets.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
    FONTS_TEXT character_titles[2][2];
    FONTS_TEXT shot_titles[2][2];
    FONTS_TEXT choose;
    FONTS_TEXT cleared;
} SELECT_ASSETS;

// Loads SLB1 and compiled titles into the caller's OP arena. Leaves out
// empty on failure; release the arena to discard partial allocations.
RESULT SelectAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    SELECT_ASSETS *out);
