#pragma once

#include "core/archive/format.h"
#include "core/base/result.h"

// Mounts th11's data files into Host_GetFiles: th11.dat above the data
// directory.

// Describes th11.dat: THA1 with th11's keys.
extern const ARCHIVE_FORMAT g_DataFormat;

#define DATA_ARCHIVE_COUNT 1

// Names the files that the data directory must hold, as g_GameDesc's
// data_files: th11.dat. Music playback looks for the optional thbgm.dat.
extern const char *const g_DataArchives[DATA_ARCHIVE_COUNT];

// Mounts th11.dat of Host_GetFiles into it at priority 11. An archive that
// is missing, or that has no th11_0100a.ver, is a failure: the original
// refuses to start without the version file of 1.00a. thbgm.dat goes
// unchecked, as the original only looks for it.
RESULT Data_Mount(void);
