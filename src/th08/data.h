#pragma once

#include "core/archive/format.h"
#include "core/base/result.h"

// Mounts th08's data files into Host_GetFiles: th08.dat above the data
// directory. The host mounts the mods above them. Callers open files with
// Vfs_Open on Host_GetFiles, VFS_STREAM for thbgm.dat.

// Describes th08.dat: PBGZ with th08's keys for its encrypted entries.
extern const ARCHIVE_FORMAT g_DataFormat;

#define DATA_ARCHIVE_COUNT 2

// Names the files that the data directory must hold, as g_GameDesc's
// data_files: th08.dat and thbgm.dat.
extern const char *const g_DataArchives[DATA_ARCHIVE_COUNT];

// Mounts th08.dat of Host_GetFiles into it at priority 11. An archive that
// is missing, or that has no th08_0100d.ver, is a failure: the original
// refuses to start without the version file of 1.00d. So is a thbgm.dat
// that is missing or is not that of 1.00, which the original refuses as
// well.
RESULT Data_Mount(void);
