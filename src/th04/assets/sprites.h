#pragma once

#include "core/gfx/types.h"
#include "core/io/reader.h"

typedef enum {
    CDG_COLORS,
    CDG_ALPHA_COLORS,
    CDG_ALPHA,
} CDG_LAYOUT;

typedef struct {
    uint8_t color;
    // Retains the raw alpha bit; colors outside the mask remain available.
    bool mask;
} SPRITE_PIXEL;

typedef struct {
    uint16_t width;
    uint16_t height;
    uint16_t count;
    CDG_LAYOUT layout;
    const SPRITE_PIXEL *pixels;
} SPRITE_BANK;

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

// Decodes bottom-up CDG/CD2 planes into top-down pixels, image after image.
// Colors-only banks cover every pixel, including index zero. Alpha-only
// banks have color zero. Ignores DOS address fields. Leaves out empty on
// failure.
RESULT Sprites_LoadCdg(
    READER *reader, const ALLOCATOR *allocator, SPRITE_BANK *out);

void Sprites_Free(SPRITE_BANK *bank, const ALLOCATOR *allocator);

// Loads four-bit BFNT images into five top-down planes, alpha first.
// Converts the selected local image range into tiny packets when at most
// four nonzero colors occur. Retains raw bytes on conversion failure and
// trailing bytes on success. A nonempty range requires 16 or 32 square
// images. Retains the optional raw palette without importing it. Leaves
// out empty on load failure.
RESULT Sprites_LoadPatterns(
    READER *reader, const ALLOCATOR *allocator, uint16_t tiny_first,
    uint16_t tiny_count, PATTERN_BANK *out);

void Sprites_FreePatterns(PATTERN_BANK *bank, const ALLOCATOR *allocator);

// Decodes MPN tiles into count images of 16 by 16 indices and expands the
// high nibble of each palette channel. Allows trailing bytes.
RESULT Sprites_LoadTiles(
    READER *reader, const ALLOCATOR *allocator, TILE_IMAGES *out);

void Sprites_FreeTiles(TILE_IMAGES *tiles, const ALLOCATOR *allocator);

// Loads exactly 16 transition cels of 128 bytes. Leaves out unchanged on
// failure.
RESULT Sprites_LoadMasks(READER *reader, TRANSITION_MASKS *out);
