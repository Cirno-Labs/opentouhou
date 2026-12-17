#pragma once

// Holds the files that the game writes, such as HUUHI.DAT, in memory, so
// that each run starts without them, as a capture's empty work directory
// does.

// Mounts an empty overlay over the host's user files.
void RecorderUserFiles_Mount(void);
