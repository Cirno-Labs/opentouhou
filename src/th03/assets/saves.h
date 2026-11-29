#pragma once

// Reads character unlocks from YUME.NEM without importing or writing it.
// A user score file takes precedence over the original read-only file.

#include "core/vfs.h"

// Checks all four encrypted sections. On failure, leaves unlocked false;
// a clear marker in any valid section unlocks the two final characters.
RESULT Saves_LoadUnlocks(VFS *original_files, VFS *user_files, bool *unlocked);
