#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
    BFNT numerals;
    FONTS_TEXT slow_notice;
} NAME_ENTRY_ASSETS;

// Loads immutable MAINE name entry resources without changing palette,
// RNG or saves. Leaves out empty and releases partial allocations on failure.
RESULT NameEntryAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    NAME_ENTRY_ASSETS *out);

void NameEntryAssets_Free(
    NAME_ENTRY_ASSETS *assets, const ALLOCATOR *allocator);
