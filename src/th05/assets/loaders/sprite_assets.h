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
RESULT SpriteAssets_LoadCdg(
    READER *reader, const ALLOCATOR *allocator, SPRITE_BANK *out);

// Pastes the image edits of the section named path onto bank, which a
// loader has just decoded from path and draws with palette, as
// TranslatorCdg_Edits does. An opaque pixel sets mask and takes the nearest
// color, or color 0 on a CDG_ALPHA bank; on a bank with a mask, a
// transparent pixel unsets mask and takes color 0.
void SpriteAssets_PasteCdg(
    const char *path, SPRITE_BANK *bank, const GFX_COLOR palette[16]);

// Decodes MPN tiles into count images of 16 by 16 indices and expands the
// high nibble of each palette channel. The header's last index is a word,
// at most 510 so that the tiles fit one segment. Allows trailing bytes.
RESULT SpriteAssets_LoadTiles(
    READER *reader, const ALLOCATOR *allocator, TILE_IMAGES *out);

// Loads exactly 16 transition cels of 128 bytes. Leaves out unchanged on
// failure.
RESULT SpriteAssets_LoadMasks(READER *reader, TRANSITION_MASKS *out);
