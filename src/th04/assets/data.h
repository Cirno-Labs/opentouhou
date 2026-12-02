#pragma once

// Mounts opening and gameplay resources in separate read-only namespaces.
// Both archives contain GAMEFT.BFT with different glyphs.

#include "core/vfs.h"

#define DATA_OPENING_ARCHIVE "幻想郷ED.DAT"
#define DATA_GAME_ARCHIVE "東方幻想.郷"
#define DATA_OPENING_PREFIX "op"
#define DATA_GAME_PREFIX "main"

// Validates both directories before mounting either source. The VFS takes
// their readers; a failed mount leaves its namespace unchanged.
RESULT Data_MountArchives(VFS *files);
