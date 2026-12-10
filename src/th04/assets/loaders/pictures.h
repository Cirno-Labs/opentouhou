#pragma once

#include "core/vfs.h"
#include "pc98/zun/pi.h"

// Loads exactly 16 four-bit RGB triplets. Leaves out unchanged on failure.
RESULT Pictures_LoadPalette(VFS *files, const char *path, GFX_COLOR out[16]);
