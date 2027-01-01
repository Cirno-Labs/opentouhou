#pragma once

#include "replay/recorder/snapshot.h"

#include <stddef.h>

// Moves whole buffers over a pipe or a socket between the recorder and its
// forked copies. Defined only where SNAPSHOT_AVAILABLE is 1.

// Reads exactly size bytes, or returns false at end of file or an error.
bool RecorderFd_ReadAll(int fd, void *data, size_t size);

// Writes all size bytes, or returns false on an error or a closed peer.
bool RecorderFd_WriteAll(int fd, const void *data, size_t size);
