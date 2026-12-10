#include "tests/test.h"
#include "th05/display/draw.h"
#include "th05/display/video.h"

static uint8_t M_Pixel(const size_t x, const size_t y)
{
    return g_Video->pages[0][y * VIDEO_WIDTH + x];
}

static bool M_CelBit(const uint8_t bytes[128], const size_t x, const size_t y)
{
    return (bytes[y * 4 + x / 8] & (0x80u >> (x & 7))) != 0;
}

static void M_Cel(uint8_t bytes[128])
{
    for (size_t i = 0; i < 128; i++) {
        bytes[i] = (uint8_t)(i * 37 + 11);
    }
    bytes[3] = 0xff;
}

TEST(curve_bullet_shifts_each_row_across_five_bytes_at_any_byte_parity)
{
    Video_Init(&g_HeapAllocator);
    uint8_t bytes[128];
    M_Cel(bytes);
    for (int16_t left = 64; left < 80; left++) {
        Video_Clear();
        Draw_CurveBullet(bytes, left, 10, 13);
        for (size_t y = 0; y < 32; y++) {
            for (size_t x = 0; x < 32; x++) {
                const uint8_t expected = M_CelBit(bytes, x, y) ? 13 : 0;
                CHECK_EQ_INT(M_Pixel((size_t)left + x, 10 + y), expected);
            }
            CHECK_EQ_INT(M_Pixel(63, 10 + y), 0);
            CHECK_EQ_INT(M_Pixel((size_t)left + 32, 10 + y), 0);
        }
        CHECK_EQ_INT(M_Pixel(left, 9), 0);
        CHECK_EQ_INT(M_Pixel(left, 42), 0);
    }
    Video_Shutdown();
}

TEST(curve_bullet_rolls_rows_past_400_to_the_top)
{
    Video_Init(&g_HeapAllocator);
    uint8_t bytes[128];
    M_Cel(bytes);
    Draw_CurveBullet(bytes, 101, 390, 6);
    for (size_t y = 0; y < 32; y++) {
        for (size_t x = 0; x < 32; x++) {
            const uint8_t expected = M_CelBit(bytes, x, y) ? 6 : 0;
            CHECK_EQ_INT(M_Pixel(101 + x, (390 + y) % 400), expected);
        }
    }
    CHECK_EQ_INT(M_Pixel(101 + 24, 22), 0);
    Video_Shutdown();
}

TEST(curve_bullet_keeps_the_fifth_byte_carry_in_the_next_row)
{
    Video_Init(&g_HeapAllocator);
    uint8_t bytes[128] = {};
    bytes[3] = 0x01;
    Draw_CurveBullet(bytes, 639, 0, 9);
    CHECK_EQ_INT(M_Pixel(639 + 31 - 640, 1), 9);
    Video_Shutdown();
}

TEST(backdrop_rows_fill_the_playfield_width_from_top)
{
    Video_Init(&g_HeapAllocator);
    Draw_BackdropRows(208, 176, 11);
    for (size_t y = 206; y < 386; y++) {
        const bool inside = y >= 208 && y < 384;
        CHECK_EQ_INT(M_Pixel(31, y), 0);
        CHECK_EQ_INT(M_Pixel(32, y), inside ? 11 : 0);
        CHECK_EQ_INT(M_Pixel(415, y), inside ? 11 : 0);
        CHECK_EQ_INT(M_Pixel(416, y), 0);
    }
    Video_Shutdown();
}

TEST(band_fills_two_strips_around_a_32_pixel_gap)
{
    Video_Init(&g_HeapAllocator);
    Draw_Band(336, 1);
    for (size_t x = 24; x < 424; x++) {
        const bool strip = (x >= 32 && x < 208) || (x >= 240 && x < 416);
        CHECK_EQ_INT(M_Pixel(x, 336), strip ? 1 : 0);
        CHECK_EQ_INT(M_Pixel(x, 383), strip ? 1 : 0);
        CHECK_EQ_INT(M_Pixel(x, 335), 0);
        CHECK_EQ_INT(M_Pixel(x, 384), 0);
    }
    Video_Shutdown();
}
