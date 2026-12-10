#pragma once

#include "th05/assets/loaders/sprite_assets.h"
#include "th05/session.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
    // One 224 by 160 picture per character, then the locked picture.
    SPRITE_BANK portraits[CHARACTER_COUNT];
    SPRITE_BANK locked;
    // The 64 by 16 Cleared!! mark, with alpha.
    SPRITE_BANK cleared;
} SELECT_ASSETS;

// Loads SLB1 and the SL pictures into the caller's OP arena. Leaves out
// empty on failure; release the arena to discard partial allocations.
RESULT SelectAssets_Load(
    VFS *files, const ALLOCATOR *allocator, SELECT_ASSETS *out);
