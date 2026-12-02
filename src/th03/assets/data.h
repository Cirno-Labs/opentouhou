#pragma once

// Mounts the opening/MAINL and battle PF archives through the read-only VFS.

#include "core/vfs.h"

#define DATA_OPENING_ARCHIVE "夢時空1.DAT"
#define DATA_BATTLE_ARCHIVE "夢時空2.DAT"

// Mounts both archives only after both directories validate. The VFS owns
// their readers; a failed mount leaves its namespace unchanged.
RESULT Data_MountArchives(VFS *files);
