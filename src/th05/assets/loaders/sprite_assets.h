#pragma once

#include "core/gfx/types.h"
#include "core/io/reader.h"

typedef struct {
    uint16_t count;
    GFX_COLOR palette[16];
    const uint8_t *pixels;
} TILE_IMAGES;

typedef struct {
    uint8_t bytes[16][128];
} TRANSITION_MASKS;

typedef struct {
    uint8_t bytes[24][128];
} DISSOLVE_MASKS;

// Decodes MPN tiles into count images of 16 by 16 indices and expands the
// high nibble of each palette channel. The header's last index is a word,
// at most 510 so that the tiles fit one segment. Allows trailing bytes.
RESULT SpriteAssets_LoadTiles(
    READER *reader, const ALLOCATOR *allocator, TILE_IMAGES *out);

// Loads exactly 16 transition cels of 128 bytes. Leaves out unchanged on
// failure.
RESULT SpriteAssets_LoadMasks(READER *reader, TRANSITION_MASKS *out);
