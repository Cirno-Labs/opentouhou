#pragma once

#include "core/base/result.h"

// Mounts th06's data files into Host_GetFiles: the six archives above the
// data directory, which keeps the files no archive has. The host mounts
// the mods above them.

#define DATA_ARCHIVE_COUNT 6

// Names the six archives that Data_Mount mounts, in that order.
extern const char *const g_DataArchives[DATA_ARCHIVE_COUNT];

// Mounts 紅魔郷IN, MD, ST, TL, CM and ED.DAT of Host_GetFiles into it at
// priorities 11 to 16. A file in more than one archive comes from the
// earliest in that order. An archive that is missing, or that has no
// ver0102.dat, is a failure.
RESULT Data_Mount(void);
