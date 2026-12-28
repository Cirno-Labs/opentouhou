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

// Returns whether path holds marker once SdlHost_MountData mounts it.
bool SdlHost_HoldsData(const char *path, const char *marker);

// Looks in dir for the files ending in .hdi or .zip that hold marker, as
// SdlHost_HoldsData tells. Sets *out to the path of the one such file, or
// to nullptr when there is none or dir cannot be listed; Mem_Free releases
// it. Reports failure, naming every such file, when there are several.
RESULT SdlHost_FindDataBeside(const char *dir, const char *marker, char **out);
