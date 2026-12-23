#include "replay/retail/pixels.h"
#include "tests/test.h"

#include <string.h>

enum {
    M_WIDTH = 5,
    M_HEIGHT = 2,
    // Pads each row, as a driver may.
    M_PITCH = M_WIDTH * 4 + 12,
};

TEST(x8r8g8b8_rows_copy_as_rgba_with_full_alpha)
{
    uint8_t bits[M_HEIGHT * M_PITCH];
    memset(bits, 0xee, sizeof(bits));
    for (int32_t y = 0; y < M_HEIGHT; y++) {
        for (int32_t x = 0; x < M_WIDTH; x++) {
            uint8_t *const pixel = &bits[y * M_PITCH + x * 4];
            pixel[0] = (uint8_t)(0x40 + y);
            pixel[1] = (uint8_t)(0x80 + x);
            pixel[2] = (uint8_t)(16 * y + x);
            pixel[3] = 0x11;
        }
    }
    IMAGE image = {};
    Pixels_ToImage(bits, M_PITCH, PIXELS_X8R8G8B8, M_WIDTH, M_HEIGHT, &image);
    CHECK_EQ_INT(image.width, M_WIDTH);
    CHECK_EQ_INT(image.height, M_HEIGHT);
    for (int32_t y = 0; y < M_HEIGHT; y++) {
        for (int32_t x = 0; x < M_WIDTH; x++) {
            const uint8_t *const pixel =
                &image.pixels[(size_t)(y * M_WIDTH + x) * 4];
            CHECK_EQ_INT(pixel[0], 16 * y + x);
            CHECK_EQ_INT(pixel[1], 0x80 + x);
            CHECK_EQ_INT(pixel[2], 0x40 + y);
            CHECK_EQ_INT(pixel[3], 255);
        }
    }
    Image_Free(&image);
}

TEST(r5g6b5_rows_widen_into_given_pixels)
{
    // White, red, green, blue and black, then a padding pixel.
    const uint16_t bits[] = { 0xffff, 0xf800, 0x07e0, 0x001f, 0x0000, 0x1234 };
    const uint8_t expected[] = {
        255, 255, 255, 255, 255, 0,   0, 255, 0, 255,
        0,   255, 0,   0,   255, 255, 0, 0,   0, 255,
    };
    IMAGE image = Image_Create(M_WIDTH, 1, &g_HeapAllocator);
    uint8_t *const pixels = image.pixels;
    Pixels_ToImage(bits, sizeof(bits), PIXELS_R5G6B5, M_WIDTH, 1, &image);
    CHECK(image.pixels == pixels);
    CHECK(memcmp(image.pixels, expected, sizeof(expected)) == 0);
    Image_Free(&image);
}

TEST(supported_formats_and_sizes_pass)
{
    IMAGE image = Image_Create(M_WIDTH, M_HEIGHT, &g_HeapAllocator);
    CHECK(Result_Ignore(
        Pixels_Check(PIXELS_A8R8G8B8, M_WIDTH, M_HEIGHT, &image)));
    CHECK(Result_Ignore(Pixels_Check(PIXELS_R5G6B5, 7, 3, &(IMAGE) {})));
    Image_Free(&image);
}

TEST(unsupported_format_fails)
{
    // D3DFMT_A1R5G5B5.
    CHECK(!Result_Ignore(Pixels_Check(25, M_WIDTH, M_HEIGHT, &(IMAGE) {})));
}

TEST(out_of_another_size_fails)
{
    IMAGE image = Image_Create(M_WIDTH + 1, M_HEIGHT, &g_HeapAllocator);
    CHECK(!Result_Ignore(
        Pixels_Check(PIXELS_X8R8G8B8, M_WIDTH, M_HEIGHT, &image)));
    Image_Free(&image);
}
