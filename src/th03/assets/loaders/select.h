#pragma once

// Loads what the character select draws: its portraits, panels and palette.

#include "th03/assets/loaders/sprite_assets.h"

#include "core/gfx/types.h"
#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

typedef struct {
    GFX_COLOR palette[16];
    SPRITE_BANK portraits[9];
    SPRITE_BANK question;
    SPRITE_BANK stats;
    SPRITE_BANK extra;
    SPRITE_BANK extras;
    BFNT names;
} SELECT_ASSETS;

// Loads both portrait palettes and the character select panels. The
// allocator keeps all storage, including partial loads.
RESULT SelectAssets_Load(
    VFS *files, const ALLOCATOR *allocator, SELECT_ASSETS *out);
