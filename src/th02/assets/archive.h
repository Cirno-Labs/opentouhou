#pragma once

// The game's PF archive 東方封魔.録, mounted over the data folder so that
// its files open like loose ones.

#include "core/vfs.h"

// Mounts the game's archive into files.
RESULT Archive_Mount(VFS *files);
