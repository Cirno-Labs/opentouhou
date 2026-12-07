#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/input.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE picture;
    BFNT windows;
    FONTS_TEXT captions[2];
    FONTS_TEXT choices[2][3];
    FONTS_TEXT help[2][9];
} SETUP_ASSETS;

// Loads the setup picture, windows and compiled text into the caller's OP
// arena. Leaves out empty on failure; the parent releases partial allocations.
RESULT SetupAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    SETUP_ASSETS *out);
