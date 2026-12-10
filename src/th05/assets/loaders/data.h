#pragma once

// Mounts the opening and ending, gameplay and music room archives in
// separate read-only namespaces.

#include "core/vfs.h"

#define DATA_OPENING_ARCHIVE "怪綺談1.DAT"
#define DATA_GAME_ARCHIVE "怪綺談2.DAT"
#define DATA_MUSIC_ARCHIVE "MUSIC.DAT"
#define DATA_OPENING_PREFIX "op"
#define DATA_GAME_PREFIX "main"
#define DATA_MUSIC_PREFIX "music"

// Validates all three directories before mounting any source. The VFS
// takes their readers; a failed mount leaves every namespace unchanged.
RESULT Data_MountArchives(VFS *files);
