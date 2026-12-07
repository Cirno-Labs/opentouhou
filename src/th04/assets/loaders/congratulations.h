#pragma once

#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct CONGRATULATIONS_DATA CONGRATULATIONS_DATA;

struct CONGRATULATIONS_DATA {
    PI_IMAGE pictures[CHARACTER_COUNT][5];
};

typedef struct {
    const CONGRATULATIONS_DATA *data;
} CONGRATULATIONS_ASSETS;

// Preloads both characters' five rank pictures. Leaves out empty and
// releases partial allocations on failure.
RESULT CongratulationsAssets_Load(
    VFS *files, const ALLOCATOR *allocator, CONGRATULATIONS_ASSETS *out);

void CongratulationsAssets_Free(
    CONGRATULATIONS_ASSETS *assets, const ALLOCATOR *allocator);
