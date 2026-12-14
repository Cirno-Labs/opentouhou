#include "tests/test.h"
#include "th04/display/draw.h"
#include "th04/display/patterns.h"
#include "th04/display/video.h"

static const uint8_t m_RoundInsets[] = { 6, 4, 3, 2, 1, 1, 0, 0, 0 };
static const uint8_t m_LargeExpected[2][8] = {
    { 9, 10, 12, 8, 8, 8, 8, 8 },
    { 8, 8, 8, 8, 8, 2, 8, 9 },
};

static const uint8_t m_ZoomColors[5] = { 0, 0x80, 0x40, 0x20, 0 };

static const MATH16_VECTOR m_Polygon[] = {
    { 10, 10 }, { 20, 10 }, { 20, 20 }, { 10, 20 }, { 10, 10 },
};

static uint8_t M_Pixel(const size_t x, const size_t y)
{
    return g_Video->pages[0][y * VIDEO_WIDTH + x];
}

TEST(rounded_selection_box_has_inclusive_midpoint_corners)
{
    const CLIP screen = { 0, 0, 639, 399 };
    Video_Init(&g_HeapAllocator);
    Draw_RoundBoxFill(&screen, 272, 376, 80, 312, 8, 2);
    for (int y = 0; y < VIDEO_HEIGHT; y++) {
        int inset = 0;
        if (y >= 312 && y < 320) {
            inset = m_RoundInsets[y - 312];
        } else if (y > 368 && y <= 376) {
            inset = m_RoundInsets[376 - y];
        }
        for (int x = 0; x < VIDEO_WIDTH; x++) {
            const bool inside =
                y >= 312 && y <= 376 && x >= 80 + inset && x <= 272 - inset;
            CHECK_EQ_INT(M_Pixel(x, y), inside ? 2 : 0);
        }
    }
    Video_Clear();
    Draw_RoundBoxFill(&screen, 10, 10, 12, 12, UINT16_MAX, 3);
    CHECK_EQ_INT(M_Pixel(10, 10), 3);
    CHECK_EQ_INT(M_Pixel(11, 10), 3);
    CHECK_EQ_INT(M_Pixel(10, 11), 3);
    CHECK_EQ_INT(M_Pixel(12, 11), 3);
    CHECK_EQ_INT(M_Pixel(11, 12), 3);
    Video_Shutdown();
}

TEST(polygon_ors_inclusive_edges_without_touching_other_storage)
{
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        Video_WritePixel(i, 0, i < VIDEO_VISIBLE_SIZE ? 14 : 9);
    }
    Draw_Polygon(m_Polygon, 4, 1);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        const size_t x = i % VIDEO_WIDTH;
        const size_t y = i / VIDEO_WIDTH;
        const uint8_t expected = i >= VIDEO_VISIBLE_SIZE //
            ? 9
            : x >= 10 && x <= 20 && y >= 10 && y <= 20 //
                ? 15
                : 14;
        CHECK_EQ_INT(g_Video->pages[1][i], expected);
        CHECK_EQ_INT(g_Video->pages[0][i], 0);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Video_Shutdown();
}

TEST(rounded_box_retains_word_relative_clip_rejection)
{
    const CLIP clip = { 32, 16, 415, 383 };
    Video_Init(&g_HeapAllocator);
    Draw_RoundBoxFill(&clip, INT16_MIN, 0, INT16_MAX, 399, 0, 5);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 0);
    }
    Draw_RoundBoxFill(&clip, 40, 30, 30, 10, 0, 7);
    CHECK_EQ_INT(M_Pixel(31, 16), 0);
    CHECK_EQ_INT(M_Pixel(32, 16), 7);
    CHECK_EQ_INT(M_Pixel(40, 30), 7);
    CHECK_EQ_INT(M_Pixel(41, 30), 0);
    CHECK_EQ_INT(M_Pixel(40, 31), 0);
    Video_Shutdown();
}

TEST(stage_clip_wrap_and_circle_zero_radius)
{
    Video_Init(&g_HeapAllocator);
    Draw_StageLine(-32768, 0, 16, 5);
    CHECK_EQ_INT(M_Pixel(32, 16), 5);
    CHECK_EQ_INT(M_Pixel(415, 16), 5);
    CHECK_EQ_INT(M_Pixel(31, 16), 0);
    Draw_StageLine(415, 32, 383, 6);
    CHECK_EQ_INT(M_Pixel(32, 383), 6);
    CHECK_EQ_INT(M_Pixel(415, 383), 6);
    Draw_StageLine(32, 415, 384, 7);
    CHECK_EQ_INT(M_Pixel(32, 384), 0);
    Video_Clear();
    Draw_CircleFill((MATH16_VECTOR) { 32, 16 }, 0, 3);
    CHECK_EQ_INT(M_Pixel(32, 16), 3);
    const CLIP clip = { 0, 0, 639, 399 };
    Draw_Circle(&clip, (MATH16_VECTOR) { 10, 10 }, 0, 7);
    CHECK_EQ_INT(M_Pixel(10, 10), 0);
    Draw_Circle(&clip, (MATH16_VECTOR) { 10, 10 }, 3, 7);
    CHECK_EQ_INT(M_Pixel(7, 10), 7);
    CHECK_EQ_INT(M_Pixel(13, 10), 7);
    CHECK_EQ_INT(M_Pixel(10, 7), 7);
    CHECK_EQ_INT(M_Pixel(10, 13), 7);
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

TEST(cdg_clear_then_or_keeps_color_outside_alpha)
{
    Video_Init(&g_HeapAllocator);
    SPRITE_PIXEL pixels[64] = {};
    pixels[0] = (SPRITE_PIXEL) { .mask = true, .color = 1 };
    pixels[1].color = 4;
    SPRITE_BANK bank = {
        .width = 32,
        .height = 2,
        .count = 1,
        .layout = CDG_ALPHA_COLORS,
        .pixels = pixels,
    };
    const CLIP clip = { 0, 0, 639, 399 };
    Draw_BoxFill(&clip, 0, 0, 639, 399, 2);
    Draw_Sprite(&bank, 0, 8, 10);
    CHECK_EQ_INT(M_Pixel(8, 10), 1);
    CHECK_EQ_INT(M_Pixel(9, 10), 6);
    CHECK_EQ_INT(M_Pixel(10, 10), 2);
    Draw_OpaqueSprite(&bank, 0, 40, 10);
    CHECK_EQ_INT(M_Pixel(40, 10), 1);
    CHECK_EQ_INT(M_Pixel(41, 10), 4);
    CHECK_EQ_INT(M_Pixel(42, 10), 0);
    Video_Clear();
    memset(pixels, 0, sizeof(pixels));
    pixels[32].color = 1;
    pixels[32].mask = true;
    Draw_Sprite(&bank, 0, -8, 10);
    CHECK_EQ_INT(g_Video->pages[0][72568], 1);
    Video_Clear();
    Draw_OpaqueSprite(&bank, 0, -8, 10);
    CHECK_EQ_INT(g_Video->pages[0][7032], 1);
    Video_Shutdown();
}

TEST(cdg_rolling_plane_preserves_rgb_and_mask_paint_keeps_tail)
{
    Video_Init(&g_HeapAllocator);
    SPRITE_PIXEL pixels[64] = {};
    pixels[0].color = pixels[32].color = 1;
    const SPRITE_BANK bank = {
        .width = 32,
        .height = 2,
        .count = 1,
        .layout = CDG_COLORS,
        .pixels = pixels,
    };
    Video_WritePixel(399 * 640 + 8, 0, 2);
    Video_WritePixel(8, 0, 3);
    Draw_SpriteRollPlane(&bank, 0, 15, 399, 0, 3);
    CHECK_EQ_INT(M_Pixel(8, 399), 10);
    CHECK_EQ_INT(M_Pixel(8, 0), 11);
    CHECK_EQ_INT(M_Pixel(15, 399), 0);
    Draw_SpritePlane(&bank, 0, 1, 399, 0, 5);
    CHECK_EQ_INT(M_Pixel(1, 399), 5);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE + 1], 5);
    Video_Shutdown();
}

TEST(bfnt_preshifts_and_odd_byte_destinations)
{
    Video_Init(&g_HeapAllocator);
    uint8_t pixels[16 * 3];
    for (size_t i = 0; i < sizeof(pixels); i++) {
        pixels[i] = i % 16;
    }
    const BFNT bank = {
        .width = 16,
        .height = 3,
        .count = 1,
        .bits_per_pixel = 4,
        .pixels = pixels,
    };
    const CLIP clip = { 0, 0, 639, 399 };
    for (int16_t shift = 0; shift < 16; shift++) {
        Draw_BoxFill(&clip, 0, 0, 639, 399, 7);
        Draw_Pattern(&bank, 0, 64 + shift, 10);
        for (size_t y = 0; y < 3; y++) {
            for (size_t x = 0; x < 16; x++) {
                const uint8_t color = pixels[y * 16 + x];
                CHECK_EQ_INT(
                    M_Pixel(64 + shift + x, 10 + y), color != 0 ? color : 7);
            }
        }
        CHECK_EQ_INT(M_Pixel(63 + shift, 10), 7);
        CHECK_EQ_INT(M_Pixel(80 + shift, 10), 7);
    }
    Video_Shutdown();
}

TEST(clipped_bfnt_edges_preserve_hidden_storage_and_other_page)
{
    static const int16_t origins[] = {
        -32768, -32, -31, -17, -16, -15, -9,  -8,  -7,  -1,  0,   1,     7,
        8,      608, 609, 623, 624, 625, 631, 632, 633, 639, 640, 32767,
    };
    static const int16_t rows[] = {
        -32768, -32, -31, -16, -15, -1, 0, 1, 368, 369, 384, 399, 400, 32767,
    };
    Video_Init(&g_HeapAllocator);
    Video_SetDac(1, 2, 3, 4);
    const GFX_COLOR palette = g_Video->palette[1];
    Video_AccessPage(1);
    for (size_t i = VIDEO_VISIBLE_SIZE; i < VIDEO_PAGE_SIZE; i++) {
        Video_WritePixel(i, 0, 9);
    }
    uint8_t pixels[2 * 32 * 32] = {};
    for (size_t i = 32 * 32; i < sizeof(pixels); i++) {
        pixels[i] = (i * 7 + i / 32) % 16;
    }
    const BFNT bank = {
        .width = 32,
        .height = 32,
        .count = 2,
        .bits_per_pixel = 4,
        .pixels = pixels,
    };
    uint8_t *const expected = Mem_Alloc(VIDEO_PAGE_SIZE);
    memset(
        expected + VIDEO_VISIBLE_SIZE, 9, VIDEO_PAGE_SIZE - VIDEO_VISIBLE_SIZE);
    for (size_t oy = 0; oy < sizeof(rows) / sizeof(*rows); oy++) {
        for (size_t ox = 0; ox < sizeof(origins) / sizeof(*origins); ox++) {
            Video_Clear();
            memset(expected, 0, VIDEO_VISIBLE_SIZE);
            const int32_t left = origins[ox];
            const int32_t top = rows[oy];
            for (int32_t y = 0; y < 32; y++) {
                for (int32_t x = 0; x < 32; x++) {
                    if (left + x >= 0 && left + x < VIDEO_WIDTH && top + y >= 0
                        && top + y < VIDEO_HEIGHT) {
                        expected[(top + y) * VIDEO_WIDTH + left + x] =
                            pixels[32 * 32 + y * 32 + x];
                    }
                }
            }
            Draw_ClippedPattern(&bank, 1, left, top);
            CHECK(memcmp(expected, g_Video->pages[1], VIDEO_PAGE_SIZE) == 0);
        }
    }
    Video_Clear();
    Draw_Pixel(9, 9, 13);
    Draw_ClippedPattern(&bank, 0, 8, 8);
    CHECK_EQ_INT(g_Video->pages[1][9 * VIDEO_WIDTH + 9], 13);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK(memcmp(&palette, &g_Video->palette[1], sizeof(palette)) == 0);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        if (g_Video->pages[0][i] != 0) {
            TEST_FAIL("Clipped pattern changed the other page at %zu", i);
            break;
        }
    }
    Mem_Free(expected);
    Video_Shutdown();
}

TEST(graphics_ank_effect_word_dots_and_dissolve_tables)
{
    Video_Init(&g_HeapAllocator);
    TEXT_GLYPH glyph = { .selector = 'A', .advance = 8 };
    glyph.rows[0] = 0x8000;
    Draw_Text(&glyph, 1, 0, 0, 5, 1, 16, false);
    CHECK_EQ_INT(M_Pixel(0, 0), 5);
    CHECK_EQ_INT(M_Pixel(15, 0), 5);
    CHECK_EQ_INT(M_Pixel(1, 0), 0);
    glyph.selector = ' ';
    Draw_Text(&glyph, 1, 24, 0, 7, 1, 16, false);
    CHECK_EQ_INT(M_Pixel(24, 0), 0);
    CHECK_EQ_INT(M_Pixel(39, 0), 0);
    CHECK_EQ_INT(Patterns_GetMask(PATTERN_FONT, 3, 1), 0x5555);
    CHECK_EQ_INT(Patterns_GetMask(PATTERN_TEXT_BOX, 3, 1), 0x4444);
    Video_Shutdown();
}

TEST(bold_fix_draws_the_dots_of_an_aligned_ank_glyph_left_of_it)
{
    Video_Init(&g_HeapAllocator);
    TEXT_GLYPH glyph = { .selector = 'A', .advance = 8 };
    glyph.rows[0] = 0x8000;
    Draw_Text(&glyph, 1, 8, 0, 5, 1, 16, true);
    CHECK_EQ_INT(M_Pixel(8, 0), 5);
    CHECK_EQ_INT(M_Pixel(7, 0), 5);
    CHECK_EQ_INT(M_Pixel(23, 0), 0);
    Draw_Text(&glyph, 1, 35, 0, 6, 1, 16, true);
    CHECK_EQ_INT(M_Pixel(35, 0), 6);
    CHECK_EQ_INT(M_Pixel(34, 0), 6);
    Video_Shutdown();
}

TEST(compiled_digits_and_pellet_bottom_roll)
{
    Video_Init(&g_HeapAllocator);
    const uint8_t *const rows = Patterns_GetPointDigit(0);
    Draw_PointDigit(10, 399, 0, 6);
    for (size_t y = 0; y < 8; y++) {
        for (size_t x = 0; x < 8; x++) {
            CHECK_EQ_INT(
                M_Pixel(10 + x, (399 + y) % 400),
                (rows[y] & (0x80u >> x)) != 0 ? 6 : 0);
        }
    }
    Video_Clear();
    Draw_Pellet(32, 399, true, 9);
    const uint8_t *const bottom = Patterns_GetPelletRows(true);
    for (size_t y = 0; y < 5; y++) {
        const uint8_t row = bottom[y == 0 ? 0 : y - 1];
        for (size_t x = 0; x < 8; x++) {
            CHECK_EQ_INT(
                M_Pixel(32 + x, (402 + y) % 400),
                (row & (0x80u >> x)) != 0 ? 9 : 0);
        }
    }
    Video_Shutdown();
}

TEST(picture_quarters_mask_order_and_vertical_roll)
{
    Video_Init(&g_HeapAllocator);
    uint8_t *const pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    for (size_t y = 0; y < 400; y++) {
        for (size_t x = 0; x < 640; x++) {
            pixels[y * 640 + x] = (y >= 200 ? 2 : 0) + (x >= 320 ? 1 : 0) + 1;
        }
    }
    const PI_IMAGE picture = { .width = 640, .height = 400, .pixels = pixels };
    Draw_Quarter(&picture, 3, 0, 399, 0x0080);
    CHECK_EQ_INT(M_Pixel(0, 399), 4);
    CHECK_EQ_INT(M_Pixel(0, 0), 4);
    CHECK_EQ_INT(M_Pixel(1, 399), 0);
    CHECK_EQ_INT(M_Pixel(8, 399), 0);
    Draw_Quarter(&picture, 8, 320, 0, 0xffff);
    CHECK_EQ_INT(M_Pixel(320, 0), 1);
    Mem_Free(pixels);
    Video_Shutdown();
}

TEST(raw_tiny_headers_sizes_and_vertical_roll)
{
    Video_Init(&g_HeapAllocator);
    uint8_t pixels[128 * 32] = {};
    pixels[0] = 1;
    pixels[14] = pixels[15] = 1;
    pixels[16] = 1;
    pixels[32] = 1;
    pixels[48] = 1;
    pixels[129 * 8 + 7] = 1;
    const BFNT bank = {
        .width = 128,
        .height = 32,
        .count = 1,
        .bits_per_pixel = 4,
        .pixels = pixels,
    };
    Draw_TinyPattern(&bank, 0, 7, 399, 16);
    CHECK_EQ_INT(M_Pixel(7, 399), 3);
    CHECK_EQ_INT(M_Pixel(8, 399), 0);
    CHECK_EQ_INT(M_Pixel(7, 0), 3);
    CHECK_EQ_INT(M_Pixel(7, 1), 3);
    Video_Clear();
    Draw_TinyPattern(&bank, 0, 15, 399, 32);
    CHECK_EQ_INT(M_Pixel(15, 399), 3);
    CHECK_EQ_INT(M_Pixel(31, 399), 3);
    CHECK_EQ_INT(M_Pixel(15, 0), 3);
    CHECK_EQ_INT(M_Pixel(46, 30), 3);
    pixels[0] = 0;
    Video_Clear();
    Draw_TinyPattern(&bank, 0, 15, 399, 32);
    CHECK_EQ_INT(M_Pixel(15, 399), 0);
    Draw_PointDigit(0, 0, 255, 7);
    CHECK_EQ_INT(M_Pixel(0, 0), 0);
    pixels[0] = 1;
    pixels[34 * 8] = 1;
    pixels[35 * 8 + 5] = 1;
    pixels[35 * 8 + 7] = 1;
    pixels[36 * 8] = 1;
    Draw_TinyPattern(&bank, 0, 0, 0, 16);
    CHECK_EQ_INT(M_Pixel(0, 0), 5);
    CHECK_EQ_INT(M_Pixel(0, 1), 3);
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

TEST(packed_patterns_share_super_carry_and_roll_masks)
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
        Draw_PackedPatternMask(&bank, 0, 64 + shift, 399, 0, 0x1f, true);
        CHECK_EQ_INT(M_Pixel(64 + shift, 399), 15);
        CHECK_EQ_INT(M_Pixel(65 + shift, 0), 15);
        Draw_PackedPatternMask(&bank, 0, 64 + shift, 399, 2, 5, true);
        CHECK_EQ_INT(M_Pixel(64 + shift, 399), 15);
        CHECK_EQ_INT(M_Pixel(65 + shift, 0), 5);
    }
    Video_Shutdown();
}

TEST(packed_or_mask_retains_unselected_planes_and_other_page)
{
    Video_Init(&g_HeapAllocator);
    uint8_t bytes[160] = {};
    bytes[0] = 0x80;
    bytes[2] = 0x40;
    const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 16,
        .count = 1,
        .bytes = bytes,
    };
    Video_ShowPage(1);
    for (int16_t shift = 0; shift < 16; shift++) {
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            Video_WritePixel(i, 0, 6);
        }
        Draw_OrPackedPatternMask(&bank, 0, 64 + shift, 399, 0, 9, false);
        CHECK_EQ_INT(M_Pixel(64 + shift, 399), 15);
        CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE + 65 + shift], 15);
        CHECK_EQ_INT(M_Pixel(65 + shift, 0), 6);
        CHECK_EQ_INT(M_Pixel(63 + shift, 399), 6);
        CHECK_EQ_INT(g_Video->pages[1][399 * 640 + 64 + shift], 0);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Video->visible_page, 1);
        Draw_OrPackedPatternMask(&bank, 0, 64 + shift, 399, 0, 0, false);
        CHECK_EQ_INT(M_Pixel(64 + shift, 399), 15);
        Draw_PackedPatternMask(&bank, 0, 64 + shift, 399, 0, 9, false);
        CHECK_EQ_INT(M_Pixel(64 + shift, 399), 9);
    }
    Video_Shutdown();
}

TEST(packed_negative_roll_keeps_word_alias_before_visible_row_zero)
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
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            Video_WritePixel(i, 0, 0);
        }
        const size_t hidden = VIDEO_PAGE_SIZE - 640 + 64 + shift;
        Draw_PackedPattern(&bank, 0, 64 + shift, -1, true);
        CHECK_EQ_INT(g_Video->pages[0][hidden], 1);
        CHECK_EQ_INT(M_Pixel(65 + shift, 0), 2);
        CHECK_EQ_INT(M_Pixel(64 + shift, 399), 0);
        CHECK_EQ_INT(g_Video->pages[0][hidden - 1], 0);
        Draw_PackedPatternMask(&bank, 0, 64 + shift, -1, 0, 15, true);
        CHECK_EQ_INT(g_Video->pages[0][hidden], 15);
        CHECK_EQ_INT(M_Pixel(65 + shift, 0), 15);
        CHECK_EQ_INT(g_Video->pages[1][hidden], 0);
    }
    Video_Shutdown();
}

TEST(packed_tiny_packets_overwrite_colors_and_retain_raw_mask_reads)
{
    Video_Init(&g_HeapAllocator);
    uint8_t bytes[160] = {};
    bytes[0] = 0x80;
    bytes[1] = 3;
    bytes[2] = 0x80;
    bytes[4] = 0x40;
    bytes[34] = 0x80;
    bytes[35] = 5;
    bytes[36] = 0x80;
    const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 16,
        .count = 1,
        .bytes = bytes,
    };

    Draw_PackedTinyPattern(&bank, 0, 15, 399, 16);
    CHECK_EQ_INT(M_Pixel(15, 399), 5);
    CHECK_EQ_INT(M_Pixel(16, 0), 3);
    CHECK_EQ_INT(M_Pixel(14, 399), 0);
    Video_Clear();
    Draw_PackedPatternMask(&bank, 0, 0, 10, 0, 7, false);
    CHECK_EQ_INT(M_Pixel(0, 10), 7);
    CHECK_EQ_INT(M_Pixel(14, 10), 7);
    CHECK_EQ_INT(M_Pixel(15, 10), 7);
    CHECK_EQ_INT(M_Pixel(0, 11), 7);
    bytes[34] = 0;
    Video_Clear();
    Draw_PackedTinyPattern(&bank, 0, 15, 399, 16);
    CHECK_EQ_INT(M_Pixel(15, 399), 3);
    Video_Shutdown();
}

TEST(gather_point_keeps_all_eight_rows_in_one_color_and_rolls)
{
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    for (int16_t shift = 0; shift < 16; shift++) {
        Video_Clear();
        Draw_GatherPoint(32 + shift, 396, 0x1d);
        const uint8_t *const rows = Patterns_GetPelletRows(false);
        for (size_t y = 0; y < 8; y++) {
            for (size_t x = 0; x < 8; x++) {
                CHECK_EQ_INT(
                    g_Video->pages[1][((396 + y) % 400) * 640 + 32 + shift + x],
                    (rows[y] & (0x80u >> x)) != 0 ? 13 : 0);
            }
        }
        CHECK_EQ_INT(g_Video->pages[1][396 * 640 + 31 + shift], 0);
        CHECK_EQ_INT(g_Video->pages[1][3 * 640 + 40 + shift], 0);
        CHECK_EQ_INT(g_Video->pages[0][396 * 640 + 35 + shift], 0);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Video_Shutdown();
}

TEST(packed_wave_alternates_on_positive_length_high_byte_and_keeps_raw_planes)
{
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    uint8_t bytes[30] = {};
    for (size_t row = 0; row < 3; row++) {
        bytes[row * 2] = 0x80;
        bytes[6 + row * 2] = 0x80;
        bytes[12 + row * 2] = 0x40;
    }
    const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 3,
        .count = 1,
        .bytes = bytes,
    };
    const CLIP screen = { 0, 0, 639, 399 };
    for (int16_t shift = 0; shift < 16; shift++) {
        Draw_BoxFill(&screen, 0, 0, 639, 399, 8);
        CHECK(Result_Ignore(
            Draw_PackedWave(&bank, 0, 64 + shift, 10, 256, 16, 64)));
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            const size_t x = i % 640;
            const size_t y = i / 640;
            const size_t origin = (y == 11 ? 48 : 79) + shift;
            uint8_t expected = i < VIDEO_VISIBLE_SIZE ? 8 : 0;
            if (y >= 10 && y <= 12) {
                if (x == origin) {
                    expected = 1;
                } else if (x == origin + 1) {
                    expected = 10;
                }
            }
            CHECK_EQ_INT(g_Video->pages[1][i], expected);
            CHECK_EQ_INT(g_Video->pages[0][i], 0);
        }
    }
    Video_Clear();
    CHECK(Result_Ignore(Draw_PackedWave(&bank, 0, 64, 10, 255, 16, 64)));
    CHECK_EQ_INT(g_Video->pages[1][11 * 640 + 79], 1);
    CHECK_EQ_INT(g_Video->pages[1][11 * 640 + 48], 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Video_Shutdown();
}

TEST(packed_wave_keeps_signed_byte_negation_word_aliases_and_division_failure)
{
    Video_Init(&g_HeapAllocator);
    uint8_t bytes[20] = {};
    bytes[0] = bytes[2] = bytes[4] = bytes[6] = 0x80;
    const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 2,
        .count = 1,
        .bytes = bytes,
    };
    CHECK(Result_Ignore(
        Draw_PackedWave(&bank, 0, 128, 10, INT16_MIN, INT8_MIN, 64)));
    CHECK_EQ_INT(M_Pixel(1, 10), 1);
    CHECK_EQ_INT(M_Pixel(1, 11), 1);
    CHECK_EQ_INT(M_Pixel(255, 11), 0);
    Video_Clear();
    CHECK(Result_Ignore(Draw_PackedWave(&bank, 0, 0, 0, 1, 1, 192)));
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_PAGE_SIZE - 1], 1);
    CHECK_EQ_INT(g_Video->pages[0][639], 1);
    CHECK_EQ_INT(M_Pixel(0, 0), 0);
    Video_WritePixel(VIDEO_PAGE_SIZE - 1, 0, 0);
    Video_Clear();
    CHECK(Result_Ignore(Draw_PackedWave(&bank, 0, 15, 399, 1, 0, 0)));
    CHECK(!Result_Ignore(Draw_PackedWave(&bank, 0, 32, 32, 0, 16, 64)));
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        const uint8_t expected =
            i == 399 * 640 + 15 || i == VIDEO_VISIBLE_SIZE + 15 ? 1 : 0;
        CHECK_EQ_INT(g_Video->pages[0][i], expected);
        CHECK_EQ_INT(g_Video->pages[1][i], 0);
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

TEST(packed_large_uses_unsigned_x_and_word_y_without_vertical_roll)
{
    Video_Init(&g_HeapAllocator);
    const uint8_t bytes[5] = { 0x80, 0x80, 0, 0, 0 };
    const BFNT_PATTERN_BANK bank = {
        .width = 8,
        .height = 1,
        .count = 1,
        .bytes = bytes,
    };
    Draw_PackedLargePattern(&bank, 0, -1, 0);
    CHECK_EQ_INT(g_Video->pages[0][65535], 1);
    CHECK_EQ_INT(g_Video->pages[0][65536], 1);
    CHECK_EQ_INT(g_Video->pages[0][66175], 1);
    CHECK_EQ_INT(g_Video->pages[0][66176], 1);
    CHECK_EQ_INT(M_Pixel(0, 0), 0);
    Video_Clear();
    Draw_PackedLargePattern(&bank, 0, 0, 399);
    CHECK_EQ_INT(M_Pixel(0, 399), 1);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE], 1);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE + 1], 1);
    CHECK_EQ_INT(M_Pixel(0, 0), 0);
    Video_Clear();
    Draw_PackedLargePattern(&bank, 0, 0, INT16_MIN);
    CHECK_EQ_INT(M_Pixel(0, 0), 1);
    CHECK_EQ_INT(M_Pixel(1, 1), 1);
    CHECK_EQ_INT(M_Pixel(2, 1), 0);
    Video_Shutdown();
}

TEST(packed_large_wraps_its_continuous_source_cursor_across_planes)
{
    Video_Init(&g_HeapAllocator);
    const size_t stride = 255 * 52;
    uint8_t *const bytes = Mem_AllocZ(stride * 5);
    bytes[0] = bytes[stride] = 0x80;
    const BFNT_PATTERN_BANK bank = {
        .width = 2040,
        .height = 52,
        .count = 1,
        .bytes = bytes,
    };
    Draw_PackedLargePattern(&bank, 0, 0, 0);
    CHECK_EQ_INT(M_Pixel(0, 0), 1);
    CHECK_EQ_INT(M_Pixel(1, 1), 1);
    CHECK_EQ_INT(M_Pixel(16, 98), 8);
    CHECK_EQ_INT(M_Pixel(17, 99), 8);
    CHECK_EQ_INT(M_Pixel(15, 98), 0);
    CHECK_EQ_INT(M_Pixel(18, 99), 0);
    Mem_Free(bytes);
    Video_Shutdown();
}

TEST(stage_rectangles_and_vertical_lines_keep_word_clip_arithmetic)
{
    Video_Init(&g_HeapAllocator);
    Draw_StageBoxFill(INT16_MIN, 16, 40, 18, 3);
    CHECK_EQ_INT(M_Pixel(32, 16), 0);
    Draw_StageVerticalLine(32, INT16_MIN, 32, 5);
    CHECK_EQ_INT(M_Pixel(32, 16), 0);
    Draw_StageBoxFill(40, 18, 32, 16, 3);
    CHECK_EQ_INT(M_Pixel(32, 16), 3);
    CHECK_EQ_INT(M_Pixel(40, 18), 3);
    CHECK_EQ_INT(M_Pixel(31, 16), 0);
    CHECK_EQ_INT(M_Pixel(41, 18), 0);
    CHECK_EQ_INT(M_Pixel(32, 19), 0);
    Draw_StageVerticalLine(415, 383, 380, 5);
    CHECK_EQ_INT(M_Pixel(415, 380), 5);
    CHECK_EQ_INT(M_Pixel(415, 383), 5);
    CHECK_EQ_INT(M_Pixel(415, 384), 0);
    CHECK_EQ_INT(M_Pixel(414, 380), 0);
    Video_Shutdown();
}

TEST(packed_zoom_ignores_alpha_and_keeps_reversed_zero_zoom_stamps)
{
    const BFNT_PATTERN_BANK bank = {
        .width = 8,
        .height = 1,
        .count = 1,
        .bytes = m_ZoomColors,
    };
    const CLIP screen = { 0, 0, 639, 399 };
    Video_Init(&g_HeapAllocator);
    Draw_BoxFill(&screen, 0, 0, 639, 399, 9);
    Video_WritePixel(VIDEO_VISIBLE_SIZE + 5, 0, 9);
    Video_AccessPage(1);
    Video_WritePixel(16 * 640 + 32, 0, 7);
    Video_AccessPage(0);
    Draw_PackedZoomPattern(&bank, 0, 32, 16, 3);
    CHECK_EQ_INT(M_Pixel(32, 16), 1);
    CHECK_EQ_INT(M_Pixel(34, 18), 1);
    CHECK_EQ_INT(M_Pixel(35, 16), 2);
    CHECK_EQ_INT(M_Pixel(37, 18), 2);
    CHECK_EQ_INT(M_Pixel(38, 16), 4);
    CHECK_EQ_INT(M_Pixel(40, 18), 4);
    CHECK_EQ_INT(M_Pixel(41, 16), 9);
    CHECK_EQ_INT(M_Pixel(31, 16), 9);
    CHECK_EQ_INT(M_Pixel(32, 19), 9);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE + 5], 9);
    CHECK_EQ_INT(g_Video->pages[1][16 * 640 + 32], 7);
    Video_Clear();
    Draw_PackedZoomPattern(&bank, 0, 32, 16, 0);
    CHECK_EQ_INT(M_Pixel(32, 16), 4);
    CHECK_EQ_INT(M_Pixel(31, 16), 0);
    CHECK_EQ_INT(M_Pixel(32, 15), 0);
    CHECK_EQ_INT(M_Pixel(33, 16), 0);
    CHECK_EQ_INT(M_Pixel(32, 17), 0);
    Video_Clear();
    Draw_PackedZoomPattern(&bank, 0, 32, 16, UINT16_MAX);
    CHECK_EQ_INT(M_Pixel(32, 16), 1);
    CHECK_EQ_INT(M_Pixel(31, 16), 0);
    CHECK_EQ_INT(M_Pixel(32, 17), 0);
    Video_Shutdown();
}

TEST(packed_zoom_wraps_raw_color_reads_into_the_owned_alpha_plane)
{
    Video_Init(&g_HeapAllocator);
    const size_t stride = 255 * 52;
    uint8_t *const bytes = Mem_AllocZ(stride * 5);
    bytes[3] = 0x80;
    const BFNT_PATTERN_BANK bank = {
        .width = 2040,
        .height = 52,
        .count = 1,
        .bytes = bytes,
    };
    Draw_PackedZoomPattern(&bank, 0, 0, 16, 1);
    CHECK_EQ_INT(M_Pixel(32, 65), 8);
    CHECK_EQ_INT(M_Pixel(31, 65), 0);
    CHECK_EQ_INT(M_Pixel(33, 65), 0);
    CHECK_EQ_INT(M_Pixel(32, 64), 0);
    CHECK_EQ_INT(M_Pixel(32, 66), 0);
    Mem_Free(bytes);
    Video_Shutdown();
}

TEST(packed_mono_keeps_physical_aliases_and_ignores_color_planes)
{
    uint8_t bytes[320] = {};
    memset(bytes + 32, 255, 128);
    for (size_t y = 0; y < 16; y++) {
        bytes[160 + y * 2] = 0x80;
        bytes[161 + y * 2] = 0x01;
    }
    const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 16,
        .count = 2,
        .bytes = bytes,
    };
    Video_Init(&g_HeapAllocator);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        Video_WritePixel(i, 0, 4);
    }
    Video_WritePixel(VIDEO_VISIBLE_SIZE + 5, 0, 7);
    Video_AccessPage(1);
    Video_WritePixel(398 * 640 + 7, 0, 3);
    Video_AccessPage(0);
    Draw_PackedPatternMask(&bank, 0, 7, 398, 0, 15, false);
    CHECK_EQ_INT(M_Pixel(7, 398), 4);
    Draw_PackedPatternMask(&bank, 1, 7, 398, 0, 9, false);
    CHECK_EQ_INT(M_Pixel(7, 398), 9);
    CHECK_EQ_INT(M_Pixel(22, 399), 9);
    CHECK_EQ_INT(M_Pixel(6, 398), 4);
    CHECK_EQ_INT(M_Pixel(23, 399), 4);
    CHECK_EQ_INT(M_Pixel(7, 0), 4);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE + 5], 7);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE + 7], 9);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE + 22], 9);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_PAGE_SIZE - 1], 4);
    CHECK_EQ_INT(M_Pixel(263, 0), 9);
    CHECK_EQ_INT(M_Pixel(278, 3), 9);
    CHECK_EQ_INT(g_Video->pages[1][398 * 640 + 7], 3);
    Video_Shutdown();
}

TEST(packed_mono_keeps_unsigned_x_and_wrapped_word_rows)
{
    uint8_t bytes[160] = {};
    bytes[0] = 0x80;
    bytes[1] = 0x01;
    const BFNT_PATTERN_BANK bank = {
        .width = 16,
        .height = 16,
        .count = 1,
        .bytes = bytes,
    };
    Video_Init(&g_HeapAllocator);
    Draw_PackedPatternMask(&bank, 0, -1, -100, 0, 2, false);
    CHECK_EQ_INT(M_Pixel(255, 2), 2);
    CHECK_EQ_INT(M_Pixel(270, 2), 2);
    CHECK_EQ_INT(M_Pixel(254, 2), 0);
    CHECK_EQ_INT(M_Pixel(271, 2), 0);
    Draw_PackedPatternMask(&bank, 0, INT16_MIN, 0, 0, 5, false);
    CHECK_EQ_INT(M_Pixel(128, 51), 5);
    Draw_PackedPatternMask(&bank, 0, 0, -819, 0, 6, false);
    CHECK_EQ_INT(M_Pixel(128, 0), 6);
    Draw_PackedPatternMask(&bank, 0, -1, -100, 0, 0, false);
    CHECK_EQ_INT(M_Pixel(255, 2), 0);
    CHECK_EQ_INT(M_Pixel(270, 2), 0);
    Video_Shutdown();
}
