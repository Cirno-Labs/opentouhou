#pragma once

// Declares the mod loader of a game: files that override the game's own.
// core defines none of it; the executable links the one definition.

#include "core/base/result.h"
#include "core/ini.h"
#include "core/os/folders.h"
#include "core/vfs/types.h"

// Opens the mods of game game_id as one source over files, the game's
// data files, as settings, the host's INI, choose. *out is nullptr for a
// game without mods or with none chosen. Vfs_Destroy of the VFS that
// mounts the source closes it.
RESULT Mods_Open(
    const char *game_id, const FOLDERS *folders, const INI *settings,
    VFS *files, VFS_SOURCE **out);

// Opens the mods ids of the mods folder dir for game game_id, each with the
// mods that it needs, as one source over files, as Mods_Open does with
// every other mod of the folder off. ids are "<repo>/<name>" separated by
// commas. Fails for a game without mods and for an id that does not load.
RESULT Mods_OpenStack(
    const char *game_id, const char *dir, const char *ids, VFS *files,
    VFS_SOURCE **out);

// Returns the folder that holds the mods of every game, and creates it,
// as Folders_GetSharedDir does. Mem_Free releases *out. On failure, *out
// is nullptr.
RESULT Mods_GetDir(const FOLDERS *folders, char **out);
