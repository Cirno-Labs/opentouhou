#pragma once

#include "core/gfx/types.h"
#include "core/io/reader.h"

typedef struct {
    uint16_t width;
    uint16_t height;
    uint16_t count;
    const uint8_t *bytes;
    bool has_palette;
    GFX_COLOR palette[16];
} PATTERN_BANK;

typedef struct {
    const PATTERN_BANK *bank;
    uint16_t image;
} PATTERN_IMAGE;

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

// Loads four-bit BFNT images into five top-down planes, alpha first.
// Converts the selected local image range into tiny packets when at most
// four nonzero colors occur. Retains raw bytes on conversion failure and
// trailing bytes on success. A nonempty range requires 16 or 32 square
// images. Retains the optional raw palette without importing it. Leaves
// out empty on load failure.
RESULT SpriteAssets_LoadPatterns(
    READER *reader, const ALLOCATOR *allocator, uint16_t tiny_first,
    uint16_t tiny_count, PATTERN_BANK *out);

// Decodes MPN tiles into count images of 16 by 16 indices and expands the
// high nibble of each palette channel. The header's last index is a word,
// at most 510 so that the tiles fit one segment. Allows trailing bytes.
RESULT SpriteAssets_LoadTiles(
    READER *reader, const ALLOCATOR *allocator, TILE_IMAGES *out);

// Loads exactly 16 transition cels of 128 bytes. Leaves out unchanged on
// failure.
RESULT SpriteAssets_LoadMasks(READER *reader, TRANSITION_MASKS *out);
