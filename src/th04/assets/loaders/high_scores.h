#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/input.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
} HIGH_SCORES_ASSETS;

// Loads HI01 into the caller's OP arena. Leaves out empty on failure;
// release the arena to discard partial allocations. Unlike th02's and
// th03's, it takes no font: th04's scores screen draws its text as
// gaiji.
RESULT HighScoresAssets_Load(
    VFS *files, const ALLOCATOR *allocator, HIGH_SCORES_ASSETS *out);
