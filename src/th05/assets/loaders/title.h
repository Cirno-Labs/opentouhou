#pragma once

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE slides[8];
    PI_IMAGE background;
} TITLE_ASSETS;

// Loads the eight rolling title cels and the OP1 background into the
// caller's OP arena. Leaves out empty on failure; the parent releases the
// arena and any partial allocations.
RESULT TitleAssets_Load(
    VFS *files, const ALLOCATOR *allocator, TITLE_ASSETS *out);
