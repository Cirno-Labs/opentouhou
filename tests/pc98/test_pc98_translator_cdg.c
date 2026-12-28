#include "tests/test.h"

#include "pc98/translator/cdg.h"

#include <string.h>

// Two 2x1 images, one byte per pixel: -1 when transparent, else the color.
static void M_Put(
    void *const context, const int32_t image, const int32_t x, const int32_t y,
    const int32_t color)
{
    int8_t *const pixels = context;
    pixels[(image + y) * 2 + x] = (int8_t)color;
}

static CDG_SHEET M_Sheet(int8_t *const pixels, GFX_COLOR palette[16])
{
    for (int32_t i = 0; i < 16; i++) {
        palette[i] = (GFX_COLOR) { 60, 60, 60, 255 };
    }
    palette[0] = (GFX_COLOR) { 0, 0, 0, 255 };
    palette[5] = (GFX_COLOR) { 255, 255, 255, 255 };
    memset(pixels, 7, 4);
    return (CDG_SHEET) {
        .width = 2,
        .height = 1,
        .count = 2,
        .transparent = true,
        .palette = palette,
        .put = M_Put,
        .context = pixels,
    };
}

TEST(paste_clears_magenta_pixels_of_a_sheet_with_alpha)
{
    int8_t pixels[4];
    GFX_COLOR palette[16];
    const CDG_SHEET sheet = M_Sheet(pixels, palette);
    uint8_t rgba[] = {
        0,   0,   0,   0, // transparent: keeps
        0,   0,   0,   255, // black: index 0 is a color here
        250, 250, 250, 255, // white, in the second image
        255, 0,   255, 255, // magenta: clears
    };
    const IMAGE source = { .width = 4, .height = 1, .pixels = rgba };
    TranslatorCdg_Image(&sheet, &source);
    const int8_t expected[4] = { 7, 0, 5, TRANSLATOR_CDG_CLEAR };
    CHECK(memcmp(pixels, expected, sizeof(expected)) == 0);
}

TEST(paste_keeps_magenta_pixels_of_a_sheet_without_alpha)
{
    int8_t pixels[4];
    GFX_COLOR palette[16];
    CDG_SHEET sheet = M_Sheet(pixels, palette);
    sheet.transparent = false;
    uint8_t rgba[] = {
        0,   0, 0,   0, // transparent: keeps
        255, 0, 255, 255, // magenta: keeps too
        0,   0, 0,   255, 0, 0, 0, 0,
    };
    const IMAGE source = { .width = 4, .height = 1, .pixels = rgba };
    TranslatorCdg_Image(&sheet, &source);
    const int8_t expected[4] = { 7, 7, 0, 7 };
    CHECK(memcmp(pixels, expected, sizeof(expected)) == 0);
}
