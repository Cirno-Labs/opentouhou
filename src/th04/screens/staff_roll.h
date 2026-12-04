#pragma once

#include "th04/wait.h"

#include "core/vfs.h"

typedef struct STAFF_ROLL_DATA STAFF_ROLL_DATA;

typedef struct {
    const STAFF_ROLL_DATA *data;
} STAFF_ROLL_ASSETS;

// Preloads two backgrounds and nine independently sized sprite pairs.
// Leaves out empty and releases partial allocations on failure.
RESULT StaffRoll_Load(
    VFS *files, const ALLOCATOR *allocator, STAFF_ROLL_ASSETS *out);
void StaffRoll_Free(STAFF_ROLL_ASSETS *assets, const ALLOCATOR *allocator);

// Borrows assets and the MAINE clock until End. Requires active audio
// and initialized graphics and palette. Polls no input.
void StaffRoll_Begin(const STAFF_ROLL_ASSETS *assets, WAIT_CLOCK *clock);

// Drains ready work through the next source wait or completion. Preserves
// inherited dissolve counters and freed-slot dimensions. Skips only source
// reads outside each 32000-byte snapshot plane, preserving destination bits.
// Services no device clock. Failure retains preceding effects; End is required.
RESULT StaffRoll_Update(bool *complete);
void StaffRoll_End(void);
