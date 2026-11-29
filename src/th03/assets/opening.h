#pragma once

// Loads title pictures, menu window patterns and resolved text masks.
// The allocator owns all resource storage for the opening's lifetime.

#include "th03/assets/fonts.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE title;
    PI_IMAGE background;
    BFNT window;
    TEXT_GLYPH gaiji[256];
    TEXT_GLYPH space;
} OPENING_ASSETS;

RESULT Opening_LoadAssets(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    OPENING_ASSETS *out);
