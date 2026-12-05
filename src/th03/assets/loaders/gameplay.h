#pragma once

// Loads the banks that a battle draws with.

#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/pictures.h"
#include "th03/assets/loaders/scripts.h"
#include "th03/assets/loaders/sprites.h"

#include "core/vfs.h"

typedef struct {
    PI_IMAGE frame;
    PI_IMAGE shots[18][2];
    BFNT players[18];
    SPRITE_BANK bombs[18];
    SPRITE_BANK portraits[18];
    BFNT loss;
    BFNT round;
    BFNT rings;
    TEXT_GLYPH gaiji[256];
    FORMATIONS formations;
    FONTS_TEXT results[9];
} GAMEPLAY_ASSETS;

// Loads the battle banks for all eighteen palette selections. The
// allocator keeps all storage, including partial loads.
RESULT GameplayAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);
