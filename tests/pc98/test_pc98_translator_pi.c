#include "tests/test.h"

#include "pc98/translator/pi.h"

#include <string.h>

// A 4x3 picture of index 0 with a palette of black, red, green, blue and
// two equal whites at 4 and 5; the other entries are far grays.
static PI_IMAGE M_PastePicture(uint8_t *const pixels)
{
    PI_IMAGE image = { .width = 4, .height = 3, .pixels = pixels };
    memset(pixels, 0, 12);
    for (int32_t i = 0; i < 16; i++) {
        image.palette[i] = (GFX_COLOR) { 60, 60, 60, 255 };
    }
    image.palette[0] = (GFX_COLOR) { 0, 0, 0, 255 };
    image.palette[1] = (GFX_COLOR) { 255, 0, 0, 255 };
    image.palette[2] = (GFX_COLOR) { 0, 255, 0, 255 };
    image.palette[3] = (GFX_COLOR) { 0, 0, 255, 255 };
    image.palette[4] = (GFX_COLOR) { 255, 255, 255, 255 };
    image.palette[5] = (GFX_COLOR) { 255, 255, 255, 255 };
    return image;
}

TEST(paste_takes_the_nearest_palette_color_and_skips_transparent_pixels)
{
    uint8_t pixels[12];
    PI_IMAGE image = M_PastePicture(pixels);
    uint8_t rgba[] = {
        250, 10,  0,   255, // near red
        0,   0,   200, 128, // blue, alpha just opaque enough
        0,   255, 0,   127, // green, but transparent
        240, 240, 250, 200, // white, a tie between 4 and 5
    };
    const IMAGE source = { .width = 2, .height = 2, .pixels = rgba };
    TranslatorPi_Image(&image, &source, 1, 1);
    const uint8_t expected[12] = { 0, 0, 0, 0, 0, 1, 3, 0, 0, 0, 4, 0 };
    CHECK(memcmp(pixels, expected, sizeof(expected)) == 0);
}

TEST(paste_drops_the_parts_outside_the_picture)
{
    uint8_t pixels[12];
    PI_IMAGE image = M_PastePicture(pixels);
    uint8_t rgba[3 * 3 * 4];
    for (int32_t i = 0; i < 9; i++) {
        memcpy(&rgba[i * 4], (uint8_t[]) { 0, 255, 0, 255 }, 4);
    }
    const IMAGE source = { .width = 3, .height = 3, .pixels = rgba };
    TranslatorPi_Image(&image, &source, -2, -1);
    TranslatorPi_Image(&image, &source, 3, 2);
    TranslatorPi_Image(&image, &source, 4, 0);
    TranslatorPi_Image(&image, &source, 0, -3);
    const uint8_t expected[12] = { 2, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 2 };
    CHECK(memcmp(pixels, expected, sizeof(expected)) == 0);
}
