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
    DRAW_TEXT_FONT font;
} NAME_ENTRY_ASSETS;

// Loads GAME_O.GRP and the static glyphs and those of the names and routes
// in high_scores from font. Storage belongs to allocator and must outlive the
// score scene.
RESULT NameEntryAssets_Load(
    VFS *files, const TEXT_FONT *font, const HIGH_SCORES *high_scores,
    const ALLOCATOR *allocator, NAME_ENTRY_ASSETS *out);
