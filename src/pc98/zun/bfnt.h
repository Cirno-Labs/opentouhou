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

// Loads images at one byte per pixel. Index 0 is transparent in four-bit
// sprites.
RESULT Bfnt_Load(READER *reader, const ALLOCATOR *allocator, BFNT *out);

// Releases what Bfnt_Load allocated and zeroes bfnt. Accepts a zeroed bfnt.
void Bfnt_Free(BFNT *bfnt);

// Packs 256 two-color 16x16 gaiji, with bit 15 leftmost. Any other geometry
// fails.
RESULT Bfnt_DecodeGaiji(const BFNT *bank, uint16_t out[256][16]);

// Loads four-bit images into five top-down planes, alpha first. The
// tiny_count images from tiny_first become tiny packets, 8, 16 or 32
// pixels square. The raw palette is kept unimported. On failure, out is
// empty.
RESULT Bfnt_LoadPatterns(
    READER *reader, const ALLOCATOR *allocator, uint16_t tiny_first,
    uint16_t tiny_count, BFNT_PATTERN_BANK *out);

// Releases what Bfnt_LoadPatterns allocated. It accepts a zeroed bank.
void Bfnt_FreePatterns(BFNT_PATTERN_BANK *bank);
