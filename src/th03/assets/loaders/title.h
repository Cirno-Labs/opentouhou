#pragma once

// Loads what the title draws: its pictures, the menu window and the gaiji.

#include "th03/assets/loaders/font_assets.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE title;
    PI_IMAGE background;
    BFNT window;
    TEXT_GLYPH gaiji[256];
    TEXT_GLYPH space;
} TITLE_ASSETS;

// Loads title pictures, menu window patterns and resolved text masks.
// Allocates all storage from allocator.
RESULT TitleAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    TITLE_ASSETS *out);
