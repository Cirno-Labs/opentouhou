#pragma once

#include "core/gfx/types.h"
#include "core/io/reader.h"

// Decodes ZUN's BFNT glyph and sprite bank format, a strip of
// fixed-size images sharing one palette.

typedef struct {
    int32_t width;
    int32_t height;
    int32_t count;
    uint16_t first; // code point of the first image, for glyph banks
    uint8_t bits_per_pixel; // 4 for sprites, 1 for masks
    bool has_palette;
    GFX_COLOR palette[16];
    uint8_t *pixels;
    const ALLOCATOR *allocator; // holds pixels
} BFNT;

typedef struct {
    uint16_t width;
    uint16_t height;
    uint16_t count;
    const uint8_t *bytes;
    bool has_palette;
    GFX_COLOR palette[16];
    const ALLOCATOR *allocator; // holds bytes
} BFNT_PATTERN_BANK;

typedef struct {
    const BFNT_PATTERN_BANK *bank;
    uint16_t image;
} BFNT_PATTERN_IMAGE;

// Loads BFNT images as one byte per pixel, image after image. Four-bit
// sprites may carry a palette and keep index 0 transparent; one-bit masks
// hold 0 and 1.
RESULT Bfnt_Load(READER *reader, const ALLOCATOR *allocator, BFNT *out);

// Releases what Bfnt_Load allocated and zeroes bfnt. Accepts a zeroed bfnt.
void Bfnt_Free(BFNT *bfnt);

// Packs a bank of 256 two-color 16x16 gaiji into rows, bit 15 leftmost.
// Keeps out unchanged if the bank does not have that geometry.
RESULT Bfnt_DecodeGaiji(const BFNT *bank, uint16_t out[256][16]);

// Loads four-bit BFNT images into five top-down planes, alpha first.
// Converts the selected local image range into tiny packets when at most
// four nonzero colors occur. Retains raw bytes on conversion failure and
// trailing bytes on success. A nonempty range requires 8, 16 or 32 square
// images. Retains the optional raw palette without importing it. Leaves
// out empty on load failure.
RESULT Bfnt_LoadPatterns(
    READER *reader, const ALLOCATOR *allocator, uint16_t tiny_first,
    uint16_t tiny_count, BFNT_PATTERN_BANK *out);

// Releases what Bfnt_LoadPatterns allocated and zeroes bank. Accepts a
// zeroed bank.
void Bfnt_FreePatterns(BFNT_PATTERN_BANK *bank);
