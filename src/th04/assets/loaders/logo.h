#pragma once

#include "th04/input.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE picture;
    BFNT fireworks[4];
} LOGO_ASSETS;

// Loads ZUN00 and the four ordered firework banks into the caller's OP arena.
// Leaves out empty on failure; the parent releases partial arena allocations.
RESULT LogoAssets_Load(
    VFS *files, const ALLOCATOR *allocator, LOGO_ASSETS *out);
