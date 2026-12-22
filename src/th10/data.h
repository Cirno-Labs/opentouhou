#pragma once

#include "core/archive/format.h"
#include "core/base/result.h"

// Mounts th10's data files into Host_GetFiles: th10.dat above the data
// directory. The host mounts the mods above them. Callers open files with
// Vfs_Open on Host_GetFiles, VFS_STREAM for thbgm.dat.

// Describes th10.dat: THA1 with th10's keys.
extern const ARCHIVE_FORMAT g_DataFormat;

#define DATA_ARCHIVE_COUNT 2

// Names the files that the data directory must hold, as g_GameDesc's
// data_files: th10.dat and thbgm.dat.
extern const char *const g_DataArchives[DATA_ARCHIVE_COUNT];

// Mounts th10.dat of Host_GetFiles into it at priority 11. An archive that
// is missing, or that has no th10_0100a.ver, is a failure: the original
// refuses to start without the version file of 1.00a. thbgm.dat goes
// unchecked, as the original only looks for it.
RESULT Data_Mount(void);
