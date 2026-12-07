#pragma once

// Loads what OP draws: its three pictures and the glyphs of its menu.

#include "th01/assets/loaders/font_assets.h"
#include "th01/display/draw.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE title;
    PI_IMAGE revealed;
    PI_IMAGE window;
    DRAW_TEXT_FONT font;
} TITLE_ASSETS;

// Decodes the images and caches the menu glyphs from font into allocator.
// Discard the whole allocation group on failure.
RESULT TitleAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    TITLE_ASSETS *out);
