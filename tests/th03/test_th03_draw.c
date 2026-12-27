#include "tests/test.h"
#include "th03/display/draw.h"
#include "th03/display/video.h"

#include "core/base/arena.h"

static const CLIP m_Clip = { 16, 8, 303, 191 };

static const char m_Circle200[9][10] = {
    "###......", "...###...", "......##.", ".......##", "........#",
    ".......##", "......##.", "...###...", "###......",
};

static void M_Init(ARENA *const arena)
{
    Arena_Create(arena, "TH03 drawing test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
}

static uint8_t M_Pixel(const int32_t x, const int32_t y)
{
    return g_Video->pages[g_Video->drawing_page][y * 640 + x];
}

TEST(lines_clip_inclusive_endpoints_and_reversed_directions)
{
    ARENA arena;
    M_Init(&arena);
    Draw_Line(
        &m_Clip, (MATH16_VECTOR) { -20, 8 }, (MATH16_VECTOR) { 400, 8 }, 13);
    for (int x = 0; x < 640; x++) {
        CHECK_EQ_INT(M_Pixel(x, 8), x >= 16 && x <= 303 ? 13 : 0);
    }
    Draw_Line(
        &m_Clip, (MATH16_VECTOR) { 40, 20 }, (MATH16_VECTOR) { 20, 40 }, 10);
    for (int i = 0; i <= 20; i++) {
        CHECK_EQ_INT(M_Pixel(40 - i, 20 + i), 10);
    }
    Draw_Line(
        &m_Clip, (MATH16_VECTOR) { 10, 0 }, (MATH16_VECTOR) { 10, 399 }, 15);
    CHECK_EQ_INT(M_Pixel(10, 100), 0);
    Arena_Free(&arena);
}

TEST(boxes_clip_to_the_clip_and_the_screen)
{
    ARENA arena;
    M_Init(&arena);
    Draw_BoxFill(&m_Clip, 300, 0, 400, 9, 11);
    Draw_BoxFill(&m_Clip, 20, 30, 10, 40, 11);
    const CLIP wide = { -100, -100, 1000, 1000 };
    Draw_BoxFill(&wide, -5, 398, 3, 500, 0x16);
    for (int y = 0; y < 400; y++) {
        for (int x = 0; x < 640; x++) {
            const bool clipped = x >= 300 && x <= 303 && y >= 8 && y <= 9;
            const bool wide_box = x <= 3 && y >= 398;
            CHECK_EQ_INT(M_Pixel(x, y), clipped ? 11 : wide_box ? 6 : 0);
        }
    }
    Arena_Free(&arena);
}

TEST(circles_and_filled_edges_keep_their_original_bottom_rules)
{
    ARENA arena;
    M_Init(&arena);
    Draw_Circle(&m_Clip, (MATH16_VECTOR) { 160, 100 }, 0, 15);
    CHECK_EQ_INT(M_Pixel(160, 100), 0);
    Draw_Circle(&m_Clip, (MATH16_VECTOR) { 160, 184 }, 32, 13);
    for (int x = 0; x < 640; x++) {
        CHECK_EQ_INT(M_Pixel(x, 191), 0);
    }
    const MATH16_VECTOR triangle[3] = { { 20, 20 }, { 24, 20 }, { 22, 22 } };
    Draw_Triangle(&m_Clip, triangle, 10);
    CHECK_EQ_INT(M_Pixel(20, 20), 10);
    CHECK_EQ_INT(M_Pixel(24, 20), 10);
    CHECK_EQ_INT(M_Pixel(22, 22), 10);
    CHECK_EQ_INT(M_Pixel(23, 22), 0);
    Draw_Trapezoid(&m_Clip, 8, 30, 31, 200, 50, 51, 9);
    CHECK_EQ_INT(M_Pixel(50, 191), 9);
    CHECK_EQ_INT(M_Pixel(51, 191), 9);
    CHECK_EQ_INT(M_Pixel(50, 192), 0);
    Arena_Free(&arena);
}

TEST(circles_halve_vertical_offsets_in_200_line_mode)
{
    ARENA arena;
    M_Init(&arena);
    Video_SetMode(VIDEO_200_LINES);
    Draw_Circle(&m_Clip, (MATH16_VECTOR) { 16, 68 }, 8, 13);
    for (int32_t y = 0; y < VIDEO_HEIGHT; y++) {
        for (int32_t x = 0; x < VIDEO_WIDTH; x++) {
            const bool dot = x >= 16 && x <= 24 && y >= 64 && y <= 72
                && m_Circle200[y - 64][x - 16] == '#';
            CHECK_EQ_INT(M_Pixel(x, y), dot ? 13 : 0);
        }
    }
    Arena_Free(&arena);
}

TEST(sprite_alpha_separates_clear_coverage_from_color_and_flips_banks)
{
    ARENA arena;
    M_Init(&arena);
    const CLIP screen = { 0, 0, 639, 399 };
    Draw_BoxFill(&screen, 0, 0, 639, 3, 12);
    const SPRITE_PIXEL pixels[] = {
        { 1, true, true },  { 2, false, true }, { 8, false, true },
        { 7, true, true },  { 3, true, true },  { 4, false, true },
        { 9, false, true }, { 0, true, true },
    };
    const SPRITE_BANK bank = { 4, 1, 2, pixels };
    Draw_Sprite(&bank, 0, 7, 0);
    CHECK_EQ_INT(M_Pixel(0, 0), 1);
    CHECK_EQ_INT(M_Pixel(1, 0), 14);
    CHECK_EQ_INT(M_Pixel(2, 0), 12);
    CHECK_EQ_INT(M_Pixel(3, 0), 7);
    Draw_FlippedSprite(&bank, 1, 327, 1);
    CHECK_EQ_INT(M_Pixel(320, 1), 0);
    CHECK_EQ_INT(M_Pixel(321, 1), 13);
    CHECK_EQ_INT(M_Pixel(322, 1), 12);
    CHECK_EQ_INT(M_Pixel(323, 1), 3);
    Draw_OpaqueSprite(&bank, 0, -7, 2);
    CHECK_EQ_INT(M_Pixel(0, 2), 1);
    CHECK_EQ_INT(M_Pixel(1, 2), 2);
    Arena_Free(&arena);
}

TEST(portraits_floor_negative_coordinates_and_skip_inactive_alpha_groups)
{
    ARENA arena;
    M_Init(&arena);
    SPRITE_PIXEL *const pixels =
        Arena_AllocZ(&arena, 288 * 184 * sizeof(*pixels));
    const SPRITE_BANK bank = { 288, 184, 1, pixels };
    pixels[288 + 8] = (SPRITE_PIXEL) { 2, false, true };
    pixels[288 + 9] = (SPRITE_PIXEL) { 4, true, true };
    pixels[288 + 10] = (SPRITE_PIXEL) { 8, true, false };
    Draw_Pixel(0, 0, 12);
    Draw_Pixel(1, 0, 12);
    Draw_Pixel(2, 0, 12);
    Draw_Portrait(&bank, -1, -1, true, false, false);
    CHECK_EQ_INT(M_Pixel(0, 0), 14);
    CHECK_EQ_INT(M_Pixel(1, 0), 4);
    CHECK_EQ_INT(M_Pixel(2, 0), 12);
    Draw_Portrait(&bank, -1, -1, false, true, false);
    CHECK_EQ_INT(M_Pixel(0, 0), 3);
    CHECK_EQ_INT(M_Pixel(1, 0), 4);
    CHECK_EQ_INT(M_Pixel(2, 0), 8);
    Arena_Free(&arena);
}

TEST(picture_interlace_and_transparent_patterns_use_decoded_pixels)
{
    ARENA arena;
    M_Init(&arena);
    uint8_t pixels[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    const PI_IMAGE image = { .width = 2, .height = 4, .pixels = pixels };
    Draw_Picture(&image, 10, 10, true);
    CHECK_EQ_INT(M_Pixel(10, 10), 1);
    CHECK_EQ_INT(M_Pixel(11, 10), 2);
    CHECK_EQ_INT(M_Pixel(10, 11), 5);
    CHECK_EQ_INT(M_Pixel(11, 11), 6);
    CHECK_EQ_INT(M_Pixel(10, 12), 0);
    uint8_t pattern[] = { 0, 12, 0, 13 };
    const BFNT bank = {
        .width = 2,
        .height = 2,
        .count = 1,
        .bits_per_pixel = 4,
        .pixels = pattern,
    };
    Draw_Pattern(&bank, 0, 10, 10);
    CHECK_EQ_INT(M_Pixel(10, 10), 1);
    CHECK_EQ_INT(M_Pixel(11, 10), 12);
    CHECK_EQ_INT(M_Pixel(10, 11), 5);
    CHECK_EQ_INT(M_Pixel(11, 11), 13);
    Arena_Free(&arena);
}

TEST(graphics_text_weight_truncates_leftward_expansion_and_keeps_spacing)
{
    ARENA arena;
    M_Init(&arena);
    const TEXT_GLYPH glyphs[] = {
        { .rows = { 0x8001 }, .advance = 16 },
        { .rows = { 0x8000 }, .advance = 8 },
    };
    Draw_Text(glyphs, 2, 16, 16, 15 | (1 << 4) | (3 << 6), false);
    CHECK_EQ_INT(M_Pixel(15, 16), 0);
    CHECK_EQ_INT(M_Pixel(16, 16), 15);
    CHECK_EQ_INT(M_Pixel(30, 16), 15);
    CHECK_EQ_INT(M_Pixel(31, 16), 15);
    CHECK_EQ_INT(M_Pixel(32, 16), 0);
    CHECK_EQ_INT(M_Pixel(35, 16), 15);
    CHECK_EQ_INT(M_Pixel(34, 16), 0);
    Draw_Text(glyphs, 2, 625, 20, 15, false);
    CHECK_EQ_INT(M_Pixel(625, 20), 0);
    Arena_Free(&arena);
}

TEST(graphics_text_bold_fix_draws_the_leftward_expansion)
{
    ARENA arena;
    M_Init(&arena);
    const TEXT_GLYPH halfwidth = { .rows = { 0x8000 }, .advance = 8 };
    const TEXT_GLYPH fullwidth = { .rows = { 0x8001 }, .advance = 16 };
    Draw_Text(&halfwidth, 1, 16, 16, 15 | (2 << 4), false);
    CHECK_EQ_INT(M_Pixel(15, 16), 0);
    Draw_Text(&halfwidth, 1, 16, 20, 15 | (2 << 4), true);
    CHECK_EQ_INT(M_Pixel(14, 20), 0);
    CHECK_EQ_INT(M_Pixel(15, 20), 15);
    CHECK_EQ_INT(M_Pixel(16, 20), 15);
    Draw_Text(&halfwidth, 1, 16, 24, 15 | (3 << 4), true);
    CHECK_EQ_INT(M_Pixel(13, 24), 0);
    CHECK_EQ_INT(M_Pixel(14, 24), 15);
    CHECK_EQ_INT(M_Pixel(15, 24), 15);
    Draw_Text(&fullwidth, 1, 16, 28, 15 | (2 << 4), true);
    CHECK_EQ_INT(M_Pixel(15, 28), 15);
    CHECK_EQ_INT(M_Pixel(30, 28), 15);
    Draw_Text(&halfwidth, 1, 1, 32, 15 | (3 << 4), true);
    CHECK_EQ_INT(M_Pixel(0, 32), 15);
    CHECK_EQ_INT(M_Pixel(639, 31), 0);
    Arena_Free(&arena);
}

TEST(pellet_preshifts_retain_both_edge_clipping_and_transfer_mask_dots)
{
    ARENA arena;
    M_Init(&arena);
    Draw_Pellet(8, 20, 0);
    CHECK_EQ_INT(M_Pixel(10, 20), 15);
    CHECK_EQ_INT(M_Pixel(9, 20), 0);
    CHECK_EQ_INT(M_Pixel(8, 21), 15);
    Draw_Pellet(-8, 30, 0);
    CHECK_EQ_INT(M_Pixel(0, 30), 0);
    Draw_Pellet(638, 199, 1);
    CHECK_EQ_INT(g_Video->pages[0][640 * 200], 0);
    Arena_Free(&arena);
}

TEST(battle_sprites_clip_whole_columns_and_apply_word_masks_and_or_overlap)
{
    ARENA arena;
    M_Init(&arena);
    uint8_t pixels[48 * 3];
    for (size_t i = 0; i < sizeof(pixels); i++) {
        pixels[i] = (uint8_t)(1 + (i % 48) / 16);
    }
    const SPRITE_VIEW sprite = { pixels, 48, 3, 48 };
    Draw_Pixel(32, 8, 12);
    Draw_BattleSprite(&sprite, &m_Clip, 0, 16, -1, DRAW_OR, 0xffff);
    CHECK_EQ_INT(M_Pixel(0, 8), 0);
    CHECK_EQ_INT(M_Pixel(16, 8), 2);
    CHECK_EQ_INT(M_Pixel(32, 8), 15);
    CHECK_EQ_INT(M_Pixel(48, 8), 0);
    Draw_BattleSprite(&sprite, &m_Clip, 272, 20, -1, DRAW_REPLACE, 0x0102);
    CHECK_EQ_INT(M_Pixel(278, 10), 1);
    CHECK_EQ_INT(M_Pixel(287, 10), 1);
    CHECK_EQ_INT(M_Pixel(288, 10), 0);
    CHECK_EQ_INT(M_Pixel(304, 10), 0);
    Draw_BattleSprite(&sprite, nullptr, 320, -1, 13, DRAW_REPLACE, 0xffff);
    CHECK_EQ_INT(M_Pixel(320, 0), 13);
    CHECK_EQ_INT(M_Pixel(367, 1), 13);
    CHECK_EQ_INT(M_Pixel(320, 2), 0);
    Arena_Free(&arena);
}

TEST(unclipped_battle_sprite_edges_carry_into_adjacent_stored_rows)
{
    ARENA arena;
    M_Init(&arena);
    uint8_t pixels[32];
    memset(pixels, 5, 16);
    memset(pixels + 16, 6, 16);
    const SPRITE_VIEW sprite = { pixels, 16, 2, 16 };
    Draw_BattleSprite(&sprite, nullptr, 631, 40, -1, DRAW_REPLACE, 0xffff);
    CHECK_EQ_INT(M_Pixel(631, 20), 5);
    CHECK_EQ_INT(M_Pixel(639, 20), 5);
    CHECK_EQ_INT(M_Pixel(0, 21), 5);
    CHECK_EQ_INT(M_Pixel(6, 21), 5);
    CHECK_EQ_INT(M_Pixel(7, 21), 0);
    CHECK_EQ_INT(M_Pixel(631, 21), 6);
    CHECK_EQ_INT(M_Pixel(0, 22), 6);
    Draw_BattleSprite(&sprite, nullptr, 631, 398, -1, DRAW_REPLACE, 0xffff);
    CHECK_EQ_INT(M_Pixel(631, 199), 5);
    CHECK_EQ_INT(M_Pixel(0, 200), 5);
    CHECK_EQ_INT(M_Pixel(631, 200), 0);
    CHECK_EQ_INT(M_Pixel(0, 201), 0);
    Arena_Free(&arena);
}

TEST(polygon_clips_and_preserves_other_color_bits)
{
    ARENA arena;
    M_Init(&arena);
    const CLIP screen = { 0, 0, 639, 399 };
    Draw_BoxFill(&screen, 0, 0, 639, 399, 10);
    const MATH16_VECTOR square[] = {
        { -8, -8 },
        { 12, -8 },
        { 12, 12 },
        { -8, 12 },
    };
    Draw_Polygon(square, 4, 1, DRAW_OR);
    for (int32_t y = 0; y < 400; y++) {
        for (int32_t x = 0; x < 640; x++) {
            CHECK_EQ_INT(M_Pixel(x, y), x <= 12 && y <= 12 ? 11 : 10);
        }
    }
    const MATH16_VECTOR triangle[] = {
        { 630, 390 },
        { 650, 390 },
        { 640, 410 },
    };
    Draw_Polygon(triangle, 3, 4, DRAW_REPLACE);
    CHECK_EQ_INT(M_Pixel(630, 390), 4);
    CHECK_EQ_INT(M_Pixel(639, 399), 4);
    CHECK_EQ_INT(M_Pixel(629, 390), 10);
    Arena_Free(&arena);
}
