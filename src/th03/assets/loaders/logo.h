#pragma once

// Loads the launcher logo's sprites from TOUHOU.DAT, the file that th02
// shares.

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

// Loads sixteen 64x16 sprites and their palette. Allocates the pixels from
// allocator.
RESULT LogoAssets_Load(VFS *files, const ALLOCATOR *allocator, BFNT *out);
