#pragma once

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
} HIGH_SCORES_ASSETS;

// Loads HI01 into the caller's OP arena. Leaves out empty on failure;
// release the arena to discard partial allocations. The scene draws its
// text as gaiji and its digits and rank labels from OP's SCNUM and HI_M
// banks, so it takes no font.
RESULT HighScoresAssets_Load(
    VFS *files, const ALLOCATOR *allocator, HIGH_SCORES_ASSETS *out);
