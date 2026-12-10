#pragma once

#include "th05/assets/loaders/font_assets.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

// MAINE's name entry: the score list picture, the twenty score digits
// (the second ten mark the new entry), the glyph balls' clouds and splashes
// (four of each) and their four ball cels, and the slow mode notice.
typedef struct {
    PI_IMAGE background;
    BFNT numerals;
    BFNT clouds;
    BFNT balls;
    FONTS_TEXT slow_notice;
} NAME_ENTRY_ASSETS;

// Loads HI01, SCNUM, SCTM0 and SCTM1 and resolves the notice. The
// allocator keeps all storage, including partial loads.
RESULT NameEntryAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    NAME_ENTRY_ASSETS *out);
