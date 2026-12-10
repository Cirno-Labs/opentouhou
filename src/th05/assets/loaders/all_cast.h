#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/session.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

// The all-cast roll after the Extra Stage: seven pictures per character
// and 47 credit lines.
#define ALL_CAST_SCREENS 7
#define ALL_CAST_LINES 47

typedef struct {
    // The EXED<nn>.PI pictures, by number less one; the roll never shows
    // EXED02.PI, which stays empty.
    PI_IMAGE pictures[16];
    // The picture of each character's screens, pointing into pictures.
    const PI_IMAGE *screens[CHARACTER_COUNT][ALL_CAST_SCREENS];
    FONTS_TEXT lines[ALL_CAST_LINES];
} ALL_CAST_ASSETS;

// Loads the pictures the roll shows and the glyphs of its credit lines.
// Fails on a picture other than 640 by 400. The allocator keeps all
// storage, including partial loads.
RESULT AllCastAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    ALL_CAST_ASSETS *out);
