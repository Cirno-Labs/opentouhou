#pragma once

#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE slides[6];
    PI_IMAGE background;
} TITLE_ASSETS;

// Loads the six title slides and OP1 background into the caller's OP arena.
// Leaves out empty on failure; the parent releases the arena and any partial
// allocations. The assets remain valid until the opening process ends.
RESULT TitleAssets_Load(
    VFS *files, const ALLOCATOR *allocator, TITLE_ASSETS *out);
