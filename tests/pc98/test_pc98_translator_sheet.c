#include "tests/test.h"

#include "pc98/translator/sheet.h"

#include <string.h>

TEST(paste_clears_colors_and_keeps_the_rest)
{
    // A 3x1 sheet of white, white and black.
    uint8_t pixels[3 * 4] = {
        255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 255,
    };
    IMAGE sheet = { .width = 3, .height = 1, .pixels = pixels };
    const uint8_t rgba[3 * 4] = {
        255, 0,   255, 255, // magenta, which clears
        9,   9,   9,   100, // transparent, which keeps
        200, 210, 220, 255, // a color, which the sheet takes
    };
    IMAGE source = { .width = 3, .height = 1, .pixels = (uint8_t *)rgba };
    TranslatorSheet_Image(&sheet, &source);
    const uint8_t expected[3 * 4] = {
        0, 0, 0, 255, 255, 255, 255, 255, 200, 210, 220, 255,
    };
    CHECK(memcmp(pixels, expected, sizeof(expected)) == 0);
}
