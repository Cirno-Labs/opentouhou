#pragma once

// Loads what the name entry draws: GAME_O.GRP and the glyphs of its text and
// of the names in the high scores.

#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/saves.h"
#include "th01/display/draw.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE gameover;
    FONTS_TEXT font;
} NAME_ENTRY_ASSETS;

// Loads GAME_O.GRP and the glyphs of its text and the high scores' names. Keep
// the allocator's storage until the score scene ends.
RESULT NameEntryAssets_Load(
    VFS *files, const TEXT_FONT *font, const HIGH_SCORES *high_scores,
    const ALLOCATOR *allocator, NAME_ENTRY_ASSETS *out);
