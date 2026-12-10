#pragma once

#include "th05/assets/loaders/sprite_assets.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

// The staff roll's pictures and the sprites of its space window.
#define STAFF_ROLL_PICTURES 11
#define STAFF_ROLL_PARTICLE_CELS 6
#define STAFF_ROLL_ORB_CELS 4

typedef struct {
    // STF00.CDG to STF10.CDG, each one image.
    SPRITE_BANK pictures[STAFF_ROLL_PICTURES];
    // STF01.BFT as tiny 8 by 8 patterns: the particle cels from big to
    // small, then a big and a small star.
    BFNT_PATTERN_BANK particles;
    // STF00.BFT: the orb's 32 by 32 cels.
    BFNT orb;
} STAFF_ROLL_ASSETS;

// Loads the pictures and both banks. Fails on banks with other cel sizes
// or fewer cels. The allocator keeps all storage, including partial loads.
RESULT StaffRollAssets_Load(
    VFS *files, const ALLOCATOR *allocator, STAFF_ROLL_ASSETS *out);
