#pragma once

#include "core/vfs.h"
#include "pc98/zun/pi.h"

// Loads a decoded Pi picture owned by allocator and closes its reader.
RESULT Pictures_Load(
    VFS *files, const char *path, const ALLOCATOR *allocator, PI_IMAGE *out);
