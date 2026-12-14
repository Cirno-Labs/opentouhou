#include "tests/test.h"
#include "th05/display/draw.h"
#include "th05/display/video.h"

static const uint8_t m_LargeExpected[2][8] = {
    { 9, 10, 12, 8, 8, 8, 8, 8 },
    { 8, 8, 8, 8, 8, 2, 8, 9 },
};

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

TEST(picture_rolls_rows_and_masked_picture_keeps_vram_outside_the_mask)
{
    Video_Init(&g_HeapAllocator);
    Video_Clear();
    uint8_t pixels[16 * 8];
    for (size_t i = 0; i < sizeof(pixels); i++) {
        pixels[i] = 7;
    }
    const PI_IMAGE picture = {
        .width = 16,
        .height = 8,
        .pixels = pixels,
    };
    Draw_Picture(&picture, 3, 396);
    CHECK_EQ_INT(M_Pixel(0, 396), 7);
    CHECK_EQ_INT(M_Pixel(15, 399), 7);
    CHECK_EQ_INT(M_Pixel(0, 3), 7);
    CHECK_EQ_INT(M_Pixel(16, 0), 0);
    Video_Clear();
    Draw_MaskedPicture(&picture, 0, 0, 0);
    // Cel 0 covers bit 0 of each nibble on row 1 and bit 2 on row 3.
    for (size_t x = 0; x < 16; x++) {
        CHECK_EQ_INT(M_Pixel(x, 0), 0);
        CHECK_EQ_INT(M_Pixel(x, 1), x % 4 == 3 ? 7 : 0);
        CHECK_EQ_INT(M_Pixel(x, 2), 0);
        CHECK_EQ_INT(M_Pixel(x, 3), x % 4 == 1 ? 7 : 0);
        CHECK_EQ_INT(M_Pixel(x, 5), x % 4 == 3 ? 7 : 0);
    }
    Video_Clear();
    Draw_MaskedPicture(&picture, 0, 0, 2);
    CHECK_EQ_INT(M_Pixel(0, 0), 7);
    CHECK_EQ_INT(M_Pixel(1, 0), 0);
    CHECK_EQ_INT(M_Pixel(0, 1), 0);
    CHECK_EQ_INT(M_Pixel(1, 1), 7);
    Video_Shutdown();
}

TEST(dissolve_cels_align_to_bytes_and_keep_rolling_and_hidden_tail_writes)
{
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        Video_WritePixel(i, 0, 2);
    }
    uint8_t cel[128] = {};
    cel[0] = 0x80;
    cel[5] = 0x40;
    cel[127] = 1;
    Draw_DissolveMask(cel, 15, 399, 11);
    CHECK_EQ_INT(g_Video->pages[1][399 * 640 + 8], 11);
    CHECK_EQ_INT(g_Video->pages[1][399 * 640 + 9], 2);
    CHECK_EQ_INT(g_Video->pages[1][17], 11);
    CHECK_EQ_INT(g_Video->pages[1][30 * 640 + 39], 11);
    Draw_DissolveMask(cel, 639, 368, 0xf5);
    CHECK_EQ_INT(g_Video->pages[1][368 * 640 + 632], 5);
    CHECK_EQ_INT(g_Video->pages[1][370 * 640 + 1], 5);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_VISIBLE_SIZE + 23], 5);
    CHECK_EQ_INT(g_Video->pages[0][399 * 640 + 8], 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Video_Shutdown();
}

TEST(sparks_shift_within_two_bytes_and_roll_past_row_399)
{
    Video_Init(&g_HeapAllocator);
    Draw_Spark(13, 398, 15, 12);
    static const uint8_t rows[8] = {
        0x3c, 0x42, 0x81, 0x99, 0x99, 0x81, 0x42, 0x3c,
    };
    for (size_t y = 0; y < 8; y++) {
        for (size_t x = 0; x < 8; x++) {
            CHECK_EQ_INT(
                M_Pixel(13 + x, (398 + y) % 400),
                (rows[y] & (0x80u >> x)) != 0 ? 12 : 0);
        }
        CHECK_EQ_INT(M_Pixel(12, (398 + y) % 400), 0);
        CHECK_EQ_INT(M_Pixel(21, (398 + y) % 400), 0);
    }
    Video_Shutdown();
}

TEST(circles_skip_radius_zero_and_reach_their_four_extremes)
{
    Video_Init(&g_HeapAllocator);
    const CLIP clip = { 0, 0, 639, 399 };
    Draw_Circle(&clip, (MATH16_VECTOR) { 10, 10 }, 0, 7);
    CHECK_EQ_INT(M_Pixel(10, 10), 0);
    Draw_Circle(&clip, (MATH16_VECTOR) { 10, 10 }, 3, 7);
    CHECK_EQ_INT(M_Pixel(7, 10), 7);
    CHECK_EQ_INT(M_Pixel(13, 10), 7);
    CHECK_EQ_INT(M_Pixel(10, 7), 7);
    CHECK_EQ_INT(M_Pixel(10, 13), 7);
    const CLIP playfield = { 32, 16, 415, 383 };
    Draw_Circle(&playfield, (MATH16_VECTOR) { 40, 20 }, 10, 5);
    CHECK_EQ_INT(M_Pixel(40, 30), 5);
    CHECK_EQ_INT(M_Pixel(30, 20), 0);
    CHECK_EQ_INT(M_Pixel(40, 10), 0);
    Video_Shutdown();
}

TEST(boxes_clip_to_the_clip_and_the_screen)
{
    Video_Init(&g_HeapAllocator);
    const CLIP clip = { 16, 8, 303, 191 };
    Draw_BoxFill(&clip, 300, 0, 400, 9, 11);
    Draw_BoxFill(&clip, 20, 30, 10, 40, 11);
    const CLIP wide = { -100, -100, 1000, 1000 };
    Draw_BoxFill(&wide, -5, 398, 3, 500, 0x16);
    for (int y = 0; y < VIDEO_HEIGHT; y++) {
        for (int x = 0; x < VIDEO_WIDTH; x++) {
            const bool clipped = x >= 300 && x <= 303 && y >= 8 && y <= 9;
            const bool wide_box = x <= 3 && y >= 398;
            CHECK_EQ_INT(M_Pixel(x, y), clipped ? 11 : wide_box ? 6 : 0);
        }
    }
    Video_Shutdown();
}

TEST(point_digits_roll_past_row_399_and_skip_unknown_glyphs)
{
    Video_Init(&g_HeapAllocator);
    static const uint8_t rows[8] = {
        0x00, 0x38, 0x44, 0x82, 0x82, 0x82, 0x44, 0x38,
    };
    Draw_PointDigit(10, 399, 0, 6);
    for (size_t y = 0; y < 8; y++) {
        for (size_t x = 0; x < 8; x++) {
            CHECK_EQ_INT(
                M_Pixel(10 + x, (399 + y) % 400),
                (rows[y] & (0x80u >> x)) != 0 ? 6 : 0);
        }
    }
    Video_Clear();
    Draw_PointDigit(0, 0, 12, 7);
    for (size_t y = 0; y < 8; y++) {
        for (size_t x = 0; x < 8; x++) {
            CHECK_EQ_INT(M_Pixel(x, y), 0);
        }
    }
    Video_Shutdown();
}

TEST(stage_polygons_clip_with_word_intersections_and_fill_both_ends)
{
    Video_Init(&g_HeapAllocator);
    MATH16_VECTOR points[8] = { { 100, 0 }, { 120, 40 }, { 80, 40 } };
    CHECK(Draw_StagePolygon(points, 3, 6));
    CHECK_EQ_INT(points[0].x, 108);
    CHECK_EQ_INT(points[0].y, 16);
    CHECK_EQ_INT(points[3].x, 92);
    CHECK_EQ_INT(points[3].y, 16);
    CHECK_EQ_INT(M_Pixel(100, 15), 0);
    CHECK_EQ_INT(M_Pixel(91, 16), 0);
    CHECK_EQ_INT(M_Pixel(92, 16), 6);
    CHECK_EQ_INT(M_Pixel(108, 16), 6);
    CHECK_EQ_INT(M_Pixel(109, 16), 0);
    CHECK_EQ_INT(M_Pixel(79, 40), 0);
    CHECK_EQ_INT(M_Pixel(80, 40), 6);
    CHECK_EQ_INT(M_Pixel(120, 40), 6);
    CHECK_EQ_INT(M_Pixel(121, 40), 0);
    CHECK_EQ_INT(M_Pixel(100, 41), 0);
    MATH16_VECTOR outside[8] = { { 0, 100 }, { 31, 100 }, { 31, 200 } };
    CHECK(!Draw_StagePolygon(outside, 3, 6));
    CHECK_EQ_INT(M_Pixel(31, 100), 0);
    Video_Shutdown();
}

TEST(stage_circle_fills_clip_to_the_playfield)
{
    Video_Init(&g_HeapAllocator);
    Draw_CircleFill((MATH16_VECTOR) { 40, 20 }, 10, 5);
    CHECK_EQ_INT(M_Pixel(40, 30), 5);
    CHECK_EQ_INT(M_Pixel(32, 20), 5);
    CHECK_EQ_INT(M_Pixel(31, 20), 0);
    CHECK_EQ_INT(M_Pixel(40, 16), 5);
    CHECK_EQ_INT(M_Pixel(40, 15), 0);
    Video_Shutdown();
}

TEST(windowed_patterns_keep_color_zero_and_clip_to_the_window)
{
    Video_Init(&g_HeapAllocator);
    uint8_t pixels[2 * 32 * 32] = {};
    for (size_t i = 32 * 32; i < sizeof(pixels); i++) {
        pixels[i] = (uint8_t)((i * 7 + i / 32) % 16);
    }
    const BFNT bank = {
        .width = 32,
        .height = 32,
        .count = 2,
        .bits_per_pixel = 4,
        .pixels = pixels,
    };
    const CLIP screen = { 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1 };
    const CLIP window = { 101, 50, 140, 80 };
    const int16_t origins[][2] = {
        { 90, 40 }, { 115, 60 }, { 125, 70 }, { 69, 18 }, { 141, 81 },
    };
    for (size_t i = 0; i < sizeof(origins) / sizeof(*origins); i++) {
        const int16_t left = origins[i][0];
        const int16_t top = origins[i][1];
        Draw_BoxFill(&screen, 60, 10, 180, 120, 9);
        Draw_WindowedPattern(&window, &bank, 1, left, top);
        for (int32_t y = 10; y <= 120; y++) {
            for (int32_t x = 60; x <= 180; x++) {
                uint8_t expected = 9;
                const int32_t u = x - left;
                const int32_t v = y - top;
                if (x >= window.left && x <= window.right && y >= window.top
                    && y <= window.bottom && u >= 0 && u < 32 && v >= 0
                    && v < 32 && pixels[32 * 32 + v * 32 + u] != 0) {
                    expected = pixels[32 * 32 + v * 32 + u];
                }
                if (M_Pixel((size_t)x, (size_t)y) != expected) {
                    TEST_FAIL("Pixel %d,%d of origin %zu", x, y, i);
                    Video_Shutdown();
                    return;
                }
            }
        }
    }
    Video_Shutdown();
}

TEST(packed_erase_clears_only_the_given_planes_under_the_source)
{
    Video_Init(&g_HeapAllocator);
    uint8_t bytes[16 * 16 / 8 * 5] = {};
    bytes[0] = 0xf0;
    const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 16,
        .count = 1,
        .bytes = bytes,
    };
    const CLIP screen = { 0, 0, 639, 399 };
    Draw_BoxFill(&screen, 64, 395, 95, 399, 15);
    Draw_BoxFill(&screen, 64, 0, 95, 4, 15);
    Draw_PackedPatternErase(&bank, 0, 64, 399, 0, 6, true);
    CHECK_EQ_INT(M_Pixel(64, 399), 9);
    CHECK_EQ_INT(M_Pixel(67, 399), 9);
    CHECK_EQ_INT(M_Pixel(68, 399), 15);
    CHECK_EQ_INT(M_Pixel(64, 0), 15);
    Video_Shutdown();
}

TEST(packed_patterns_clear_alpha_then_or_planes_and_roll_at_row_400)
{
    Video_Init(&g_HeapAllocator);
    uint8_t bytes[160] = {};
    bytes[0] = 0x80;
    bytes[2] = 0x40;
    bytes[32] = 0x80;
    bytes[64 + 2] = 0x40;
    const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 16,
        .count = 1,
        .bytes = bytes,
    };
    for (int16_t shift = 0; shift < 16; shift++) {
        Video_Clear();
        Draw_PackedPattern(&bank, 0, 64 + shift, 399, true);
        CHECK_EQ_INT(M_Pixel(64 + shift, 399), 1);
        CHECK_EQ_INT(M_Pixel(65 + shift, 0), 2);
        CHECK_EQ_INT(M_Pixel(63 + shift, 399), 0);
        Video_Clear();
        Draw_PackedPattern(&bank, 0, 64 + shift, 399, false);
        CHECK_EQ_INT(M_Pixel(64 + shift, 399), 1);
        CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE + 65 + shift], 2);
        CHECK_EQ_INT(M_Pixel(65 + shift, 0), 0);
    }
    Video_Shutdown();
}

TEST(packed_large_doubles_both_axes_and_keeps_raw_colors_outside_alpha)
{
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    uint8_t bytes[20] = {};
    memset(bytes, 255, 10);
    bytes[10] = bytes[12] = bytes[18] = 0x80;
    bytes[11] = bytes[15] = 0x04;
    bytes[13] = 0x01;
    bytes[14] = 0x40;
    bytes[16] = 0x20;
    const BFNT_PATTERN_BANK bank = {
        .width = 8,
        .height = 2,
        .count = 2,
        .bytes = bytes,
    };
    const CLIP screen = { 0, 0, 639, 399 };
    for (int16_t shift = 0; shift < 8; shift++) {
        Video_Clear();
        Draw_BoxFill(&screen, 0, 0, 639, 399, 8);
        Draw_PackedLargePattern(&bank, 1, 64 + shift, 10);
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            const size_t x = i % 640;
            const size_t y = i / 640;
            uint8_t expected = i < VIDEO_VISIBLE_SIZE ? 8 : 0;
            if (y >= 10 && y < 14 && x >= (size_t)(64 + shift)
                && x < (size_t)(80 + shift)) {
                expected = m_LargeExpected[(y - 10) / 2][(x - 64 - shift) / 2];
            }
            CHECK_EQ_INT(g_Video->pages[1][i], expected);
            CHECK_EQ_INT(g_Video->pages[0][i], 0);
        }
    }
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Video_Shutdown();
}

TEST(packed_tiny_color_is_the_last_packet_color_the_grcg_keeps)
{
    static uint8_t bytes[2 * 160] = {};
    bytes[0] = 0x80;
    bytes[1] = 0x13;
    bytes[34] = 0x80;
    bytes[35] = 0x05;
    static const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 16,
        .count = 2,
        .bytes = bytes,
    };
    CHECK_EQ_INT(Draw_PackedTinyColor(&bank, 0, 16, 9), 5);
    CHECK_EQ_INT(Draw_PackedTinyColor(&bank, 1, 16, 9), 9);
}

TEST(packed_tiny_eight_draws_a_byte_per_row_and_never_rolls)
{
    Video_Init(&g_HeapAllocator);
    uint8_t bytes[40] = {};
    bytes[0] = 0x80;
    bytes[1] = 0x15;
    bytes[2] = 0x81;
    bytes[9] = 0x80;
    const BFNT_PATTERN_BANK bank = {
        .width = 8,
        .height = 8,
        .count = 1,
        .bytes = bytes,
    };
    Video_Clear();
    Draw_PackedTinyPattern(&bank, 0, 67, 396, 8);
    CHECK_EQ_INT(M_Pixel(66, 396), 0);
    CHECK_EQ_INT(M_Pixel(67, 396), 5);
    CHECK_EQ_INT(M_Pixel(74, 396), 5);
    CHECK_EQ_INT(M_Pixel(68, 396), 0);
    CHECK_EQ_INT(M_Pixel(67, 3), 0);
    CHECK_EQ_INT(
        g_Video->pages[0][VIDEO_VISIBLE_SIZE + 3 * VIDEO_WIDTH + 67], 5);
    CHECK_EQ_INT(Draw_PackedTinyColor(&bank, 0, 8, 9), 5);
    Video_Shutdown();
}
