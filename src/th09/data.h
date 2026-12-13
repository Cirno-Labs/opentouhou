#pragma once

#include "core/archive/format.h"
#include "core/base/result.h"

// Mounts th09's data files into Host_GetFiles: th09.dat above the data
// directory. The host mounts the mods above them. Callers open files with
// Vfs_Open on Host_GetFiles, VFS_STREAM for thbgm.dat.

// Describes th09.dat: PBGZ with th09's keys for its encrypted entries.
extern const ARCHIVE_FORMAT g_DataFormat;

#define DATA_ARCHIVE_COUNT 2

// Names the files that the data directory must hold, as g_GameDesc's
// data_files: th09.dat and thbgm.dat.
extern const char *const g_DataArchives[DATA_ARCHIVE_COUNT];

// Mounts th09.dat of Host_GetFiles into it at priority 11. An archive that
// is missing, or that has no th09_0150a.ver, is a failure: the original
// refuses to start without the version file of 1.50a. So is a thbgm.dat
// that is not th09's, which the original refuses as well, or that is
// missing: the original then plays MIDI, which is not ported.
RESULT Data_Mount(void);
