#pragma once

#include "core/base/result.h"

// Mounts th07's data files into Host_GetFiles: th07.dat above the data
// directory, which keeps the files the archive does not have. The host
// mounts the mods above them.

#define DATA_ARCHIVE_COUNT 2

// Names the files that the data directory must hold, as g_GameDesc's
// data_files: th07.dat and thbgm.dat.
extern const char *const g_DataArchives[DATA_ARCHIVE_COUNT];

// Mounts th07.dat of Host_GetFiles into it at priority 11; the archive
// finds a file by the last component of its path. Callers open files with
// Vfs_Open on Host_GetFiles, VFS_STREAM for thbgm.dat. An archive that
// is missing, or that has no th07_0100b.ver, is a failure: the original
// refuses to start without the version file of 1.00b. So is a thbgm.dat
// that is missing or is not that of 1.00, which the original refuses as
// well.
RESULT Data_Mount(void);
