#pragma once

#include "core/vfs.h"
#include "pc98/zun/pi.h"

// Loads a Pi picture and closes the file. Leaves out empty on failure.
RESULT Pictures_Load(
    VFS *files, const char *path, const ALLOCATOR *allocator, PI_IMAGE *out);

void Pictures_Free(PI_IMAGE *image, const ALLOCATOR *allocator);

// Loads exactly 16 four-bit RGB triplets. Leaves out unchanged on failure.
RESULT Pictures_LoadPalette(VFS *files, const char *path, GFX_COLOR out[16]);
