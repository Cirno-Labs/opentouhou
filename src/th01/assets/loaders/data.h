#pragma once

// Mounts the game's data archive.

#include "core/vfs.h"

// Opens the canonical UTF-8 archive name, with a literal CP932 fallback
// for POSIX data folders, and mounts it above loose files.
RESULT Data_MountArchive(VFS *vfs);
