#include "tests/test.h"
#include "th04/display/draw.h"
#include "th04/display/patterns.h"
#include "th04/display/video.h"

static uint8_t M_Pixel(const size_t x, const size_t y)
{
    return g_Video->pages[0][y * VIDEO_WIDTH + x];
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
    Draw_RollSpritePlane(&bank, 0, 0, 3, 15, 399);
    CHECK_EQ_INT(M_Pixel(8, 399), 10);
    CHECK_EQ_INT(M_Pixel(8, 0), 11);
    CHECK_EQ_INT(M_Pixel(15, 399), 0);
    Draw_SpritePlane(&bank, 0, 0, 1, 399, 5);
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

TEST(graphics_ank_effect_word_dots_and_dissolve_tables)
{
    Video_Init(&g_HeapAllocator);
    TEXT_GLYPH glyph = { .selector = 'A', .advance = 8 };
    glyph.rows[0] = 0x8000;
    Draw_Text(&glyph, 1, 0, 0, 5, 1, 16);
    CHECK_EQ_INT(M_Pixel(0, 0), 5);
    CHECK_EQ_INT(M_Pixel(15, 0), 5);
    CHECK_EQ_INT(M_Pixel(1, 0), 0);
    glyph.selector = ' ';
    Draw_Text(&glyph, 1, 24, 0, 7, 1, 16);
    CHECK_EQ_INT(M_Pixel(24, 0), 0);
    CHECK_EQ_INT(M_Pixel(39, 0), 0);
    CHECK_EQ_INT(Patterns_GetMask(PATTERN_FONT, 3, 1), 0x5555);
    CHECK_EQ_INT(Patterns_GetMask(PATTERN_TEXT_BOX, 3, 1), 0x4444);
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
    const uint8_t *const bottom = Patterns_GetPellet(true);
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
