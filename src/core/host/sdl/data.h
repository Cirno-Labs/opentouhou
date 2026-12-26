#pragma once

#include "core/archive.h"
#include "core/base/result.h"
#include "core/vfs.h"

// Mounts the data of a game from its folder, a zip of that folder, or a
// PC-98 hard disk image.

// Returns the one top-level directory, ending with '/', that every entry of
// archive that is not a directory lies below, or "" when there is none, as
// a new string that Mem_Free releases.
char *SdlHost_FindDataRoot(const ARCHIVE *archive);

// The priority at which SdlHost_MountData mounts the data.
#define SDLHOST_DATA_PRIORITY 0

// Mounts path read-only at the root of files, at SDLHOST_DATA_PRIORITY: a
// directory as it is, or a file as a zip, an .hdi or a zip that holds one .hdi.
// In an archive, the root is the shallowest directory that holds marker, such
// as "reiiden.cfg", or else SdlHost_FindDataRoot's root.
RESULT SdlHost_MountData(VFS *files, const char *path, const char *marker);
