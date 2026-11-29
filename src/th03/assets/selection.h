#pragma once

#include "th03/assets/sprites.h"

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
} SELECTION_ASSETS;

// Loads both portrait palettes and the selection panels before simulation.
// Partial allocations remain owned by allocator.
RESULT Selection_LoadAssets(
    VFS *files, const ALLOCATOR *allocator, SELECTION_ASSETS *out);
