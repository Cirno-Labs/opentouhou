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
// finds a file by the last component of its path. An archive that is
// missing or has no th07_0100b.ver, or a thbgm.dat that is missing or not
// that of 1.00, is a failure.
RESULT Data_Mount(void);
