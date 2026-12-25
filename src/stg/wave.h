#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Checks that reader holds a wave file with a format and a data chunk, and
// rewinds it. As in the original, the search misses an empty last chunk.

RESULT Wave_Check(READER *reader, const char *path);

// Converts a DirectSound volume in hundredths of a decibel to a gain.
float Wave_GetGain(int32_t hundredths_of_db);
