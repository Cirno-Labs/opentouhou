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

TEST(paste_takes_the_nearest_palette_color_and_keeps_the_rest)
{
    uint8_t pixels[12];
    PI_IMAGE image = M_PastePicture(pixels);
    pixels[3] = 2;
    uint8_t rgba[12 * 4] = {};
    const uint8_t set[][5] = {
        { 5, 250, 10, 0, 255 }, // near red
        { 6, 0, 0, 200, 128 }, // blue, alpha just opaque enough
        { 7, 0, 255, 0, 127 }, // green, but transparent
        { 10, 240, 240, 250, 200 }, // white, a tie between 4 and 5
        { 3, 255, 0, 255, 255 }, // magenta, which a PI picture keeps
    };
    for (size_t i = 0; i < sizeof(set) / sizeof(set[0]); i++) {
        memcpy(&rgba[set[i][0] * 4], &set[i][1], 4);
    }
    const IMAGE source = { .width = 4, .height = 3, .pixels = rgba };
    TranslatorPi_Image(&image, &source);
    const uint8_t expected[12] = { 0, 0, 0, 2, 0, 1, 3, 0, 0, 0, 4, 0 };
    CHECK(memcmp(pixels, expected, sizeof(expected)) == 0);
}
