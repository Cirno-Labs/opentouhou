#include "tests/test.h"

#include "pc98/translator/bfnt.h"

#include <string.h>

// Black, red, green and far grays: index 0 is the transparent one.
static void M_Palette(GFX_COLOR palette[16])
{
    for (int32_t i = 0; i < 16; i++) {
        palette[i] = (GFX_COLOR) { 60, 60, 60, 255 };
    }
    palette[0] = (GFX_COLOR) { 255, 0, 0, 255 };
    palette[1] = (GFX_COLOR) { 0, 0, 0, 255 };
    palette[2] = (GFX_COLOR) { 255, 0, 0, 255 };
    palette[3] = (GFX_COLOR) { 0, 255, 0, 255 };
}

TEST(paste_spans_the_images_side_by_side)
{
    // Two 2x2 images of index 3: the sheet is 4x2.
    uint8_t pixels[8];
    memset(pixels, 3, sizeof(pixels));
    BFNT font = {
        .width = 2,
        .height = 2,
        .count = 2,
        .bits_per_pixel = 4,
        .pixels = pixels,
    };
    GFX_COLOR palette[16];
    M_Palette(palette);
    uint8_t rgba[4 * 2 * 4] = {};
    const uint8_t row[] = {
        9,   9, 9,   0, // transparent: keeps
        250, 0, 0,   255, // red: 2, not the transparent 0
        0,   0, 0,   255, // black
        255, 0, 255, 255, // magenta: clears
    };
    memcpy(&rgba[4 * 4], row, sizeof(row));
    const IMAGE source = { .width = 4, .height = 2, .pixels = rgba };
    TranslatorBfnt_Image(&font, palette, &source);
    // Row 1 of the sheet: image 0 column 1, image 1 columns 0 and 1.
    const uint8_t expected[8] = { 3, 3, 3, 2, 3, 3, 1, 0 };
    CHECK(memcmp(pixels, expected, sizeof(expected)) == 0);
}

TEST(paste_sets_the_bits_of_a_one_bit_font)
{
    uint8_t pixels[4] = { 1, 1, 0, 1 };
    BFNT font = {
        .width = 2,
        .height = 2,
        .count = 1,
        .bits_per_pixel = 1,
        .pixels = pixels,
    };
    uint8_t rgba[] = {
        255, 0,   255, 255, // magenta: clears
        0,   0,   0,   0, // transparent: keeps
        255, 255, 255, 255, // any other opaque color sets
        0,   0,   0,   0,
    };
    const IMAGE source = { .width = 2, .height = 2, .pixels = rgba };
    TranslatorBfnt_Image(&font, nullptr, &source);
    const uint8_t expected[4] = { 0, 1, 1, 1 };
    CHECK(memcmp(pixels, expected, sizeof(expected)) == 0);
}
