#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
} SCORES_ASSETS;

// Loads HI01 into the caller's OP arena. Leaves out empty on failure;
// release the arena to discard partial allocations.
RESULT ScoresAssets_Load(
    VFS *files, const ALLOCATOR *allocator, SCORES_ASSETS *out);
