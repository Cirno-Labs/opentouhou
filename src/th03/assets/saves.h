#pragma once

// Reads YUME.NEM unlocks and imports original YUME.CFG settings once.
// User files take precedence; the original files remain read-only.

#include "th03/settings.h"

#include "core/vfs.h"

// Checks all four encrypted sections. On failure, leaves unlocked false;
// a clear marker in any valid section unlocks the two final characters.
RESULT Saves_LoadUnlocks(VFS *original_files, VFS *user_files, bool *unlocked);

// Imports the original YUME.CFG only when config.ini is absent. An empty
// config.ini blocks import. DOS process bytes have no native meaning.
// A missing original file succeeds without changing settings.
RESULT Saves_ImportSettings(
    VFS *original_files, const VFS *user_files, SETTINGS *settings);
