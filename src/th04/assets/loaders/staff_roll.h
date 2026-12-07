#pragma once

#include "th04/assets/loaders/sprites.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct STAFF_ROLL_DATA STAFF_ROLL_DATA;

struct STAFF_ROLL_DATA {
    PI_IMAGE backgrounds[2];
    SPRITE_BANK sprites[9][2];
};

typedef struct {
    const STAFF_ROLL_DATA *data;
} STAFF_ROLL_ASSETS;

// Preloads two backgrounds and nine independently sized sprite pairs.
// Leaves out empty and releases partial allocations on failure.
RESULT StaffRollAssets_Load(
    VFS *files, const ALLOCATOR *allocator, STAFF_ROLL_ASSETS *out);

void StaffRollAssets_Free(
    STAFF_ROLL_ASSETS *assets, const ALLOCATOR *allocator);
