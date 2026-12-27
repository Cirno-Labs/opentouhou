#include "tests/test.h"
#include "tests/th02/th02_video.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"

#include "core/base/arena.h"

#include <string.h>

static GFX_COLOR m_Palette[16];

TEST(gaiji_masks_replace_only_covered_pixels_and_preserve_the_other_page)
{
    ARENA arena;
    Arena_Create(&arena, "gaiji drawing test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();

    TEXT_GLYPH bank[256] = {};
    bank[5].rows[0] = 0x8101;
    bank[5].rows[15] = 0x8000;
    TestVideo_Fill(0, 7);
    TestVideo_Fill(1, 12);
    Draw_Gaiji(bank, 3, 2, 5, 0xf0, false);
    for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
        const bool covered =
            pixel == 1283 || pixel == 1290 || pixel == 1298 || pixel == 10883;
        CHECK_EQ_INT(g_Video->pages[0][pixel], covered ? 0 : 7);
        CHECK_EQ_INT(g_Video->pages[1][pixel], 12);
    }
    Arena_Free(&arena);
}

TEST(gaiji_carry_selects_the_original_next_code_including_id_255)
{
    ARENA arena;
    Arena_Create(&arena, "gaiji carry test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();

    TEXT_GLYPH bank[256] = {};
    bank[127].rows[0] = 0x8000;
    bank[128].rows[0] = 0x4000;
    bank[255].rows[0] = 0x2000;
    Draw_Gaiji(bank, 0, 0, 127, 3, true);
    Draw_Gaiji(bank, 8, 0, 255, 5, true);
    Draw_Gaiji(bank, 16, 0, 255, 6, false);
    Draw_Gaiji(bank, 24, 0, 127, 9, false);
    CHECK_EQ_INT(g_Video->pages[0][0], 0);
    CHECK_EQ_INT(g_Video->pages[0][1], 3);
    CHECK_EQ_INT(g_Video->pages[0][9], 5);
    CHECK_EQ_INT(g_Video->pages[0][18], 6);
    CHECK_EQ_INT(g_Video->pages[0][24], 9);
    Arena_Free(&arena);
}

TEST(gaiji_strings_keep_byte_column_accumulation_and_empty_string_cleanup)
{
    ARENA arena;
    Arena_Create(&arena, "gaiji string test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();

    TEXT_GLYPH bank[256] = {};
    bank[0].rows[0] = 0xffff;
    bank[1].rows[0] = 0x8000;
    const uint8_t ids[] = { 1, 1, 1, 0, 1 };
    Draw_GaijiString(bank, 0, 0, -1, ids, 13);
    CHECK_EQ_INT(g_Video->pages[0][0], 13);
    CHECK_EQ_INT(g_Video->pages[0][65535], 13);
    CHECK_EQ_INT(g_Video->pages[0][65534], 13);
    CHECK_EQ_INT(g_Video->pages[0][65533], 0);
    Draw_GaijiString(bank, 3, 1, 16, ids, 10);
    CHECK_EQ_INT(g_Video->pages[0][643], 10);
    CHECK_EQ_INT(g_Video->pages[0][659], 10);
    CHECK_EQ_INT(g_Video->pages[0][675], 10);
    const uint8_t empty[] = { 0 };
    Draw_GaijiString(bank, 0, 0, 16, empty, 12);
    CHECK_EQ_INT(g_Video->pages[0][0], 13);
    Arena_Free(&arena);
}

// Draws あ as a glyph whose top row is 0xc000, and nothing else.
static bool M_Fallback(const uint32_t code_point, TEXT_GLYPH *const glyph)
{
    memset(glyph, 0, sizeof(*glyph));
    glyph->rows[0] = 0xc000;
    glyph->advance = 16;
    return code_point == 0x3042;
}

TEST(labels_of_any_length_draw_other_characters_from_the_fallback)
{
    ARENA arena;
    Arena_Create(&arena, "label test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ClipReset();
    TEXT_GLYPH bank[256] = {};
    bank[GAIJI_LETTER_A].rows[0] = 0x8000;
    Text_SetFallback(M_Fallback);
    // 34 characters, past the original's 15 bytes.
    const char text[] = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAあéAA";
    Draw_Label(bank, 0, 0, 16, text, 9);
    CHECK_EQ_INT(g_Video->pages[0][29 * 16], 9);
    CHECK_EQ_INT(g_Video->pages[0][30 * 16], 9);
    CHECK_EQ_INT(g_Video->pages[0][30 * 16 + 1], 9);
    CHECK_EQ_INT(g_Video->pages[0][31 * 16], 0);
    CHECK_EQ_INT(g_Video->pages[0][33 * 16], 9);
    Text_SetFallback(nullptr);
    Arena_Free(&arena);
}

TEST(normal_text_weights_keep_original_sixteen_bit_overflow_and_holes)
{
    ARENA arena;
    Arena_Create(&arena, "normal text test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    const TEXT_GLYPH glyph = { { 0xa000 }, 8 };
    const uint16_t expected[] = { 0xa000, 0xe000, 0x6000, 0xe000 };
    for (uint16_t weight = 0; weight < 4; weight++) {
        TestVideo_Fill(0, 7);
        Draw_Text(&glyph, 1, 3, 0, (weight << 4) | 2, false);
        for (size_t x = 0; x < 24; x++) {
            const bool covered = x >= 3 && x < 19
                && (expected[weight] & (0x8000u >> (x - 3))) != 0;
            CHECK_EQ_INT(g_Video->pages[0][x], covered ? 2 : 7);
        }
    }
    Arena_Free(&arena);
}

TEST(bold_fix_draws_the_left_dots_of_a_glyph_and_clips_them_at_zero)
{
    ARENA arena;
    Arena_Create(&arena, "normal text test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    const TEXT_GLYPH glyph = { { 0xa000 }, 8 };
    const uint16_t expected[] = { 0x2800, 0x7800, 0x5800, 0xf800 };
    for (uint16_t weight = 0; weight < 4; weight++) {
        TestVideo_Fill(0, 7);
        Draw_Text(&glyph, 1, 3, 0, (weight << 4) | 2, true);
        for (size_t x = 0; x < 24; x++) {
            const bool covered = x >= 1 && x < 17
                && (expected[weight] & (0x8000u >> (x - 1))) != 0;
            CHECK_EQ_INT(g_Video->pages[0][x], covered ? 2 : 7);
        }
    }
    TestVideo_Fill(0, 7);
    Draw_Text(&glyph, 1, 1, 1, (3 << 4) | 2, true);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_WIDTH], 2);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_WIDTH - 1], 7);
    Arena_Free(&arena);
}

TEST(normal_text_spacing_and_right_edge_use_the_cached_cell_width)
{
    ARENA arena;
    Arena_Create(&arena, "normal text edge test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    const TEXT_GLYPH glyphs[] = {
        { { 0x8000 }, 8 },
        { { 0x8000 }, 16 },
        { { 0x8000 }, 8 },
    };
    Draw_Text(glyphs, 3, 0, 0, (7 << 6) | 5, false);
    CHECK_EQ_INT(g_Video->pages[0][0], 5);
    CHECK_EQ_INT(g_Video->pages[0][15], 5);
    CHECK_EQ_INT(g_Video->pages[0][38], 5);
    Draw_Text(glyphs, 3, 624, 0, 6, false);
    CHECK_EQ_INT(g_Video->pages[0][624], 6);
    CHECK_EQ_INT(g_Video->pages[0][632], 0);
    Draw_Text(glyphs, 1, 632, 0, 9, false);
    CHECK_EQ_INT(g_Video->pages[0][632], 9);
    Draw_Text(glyphs + 1, 1, 625, 1, 11, false);
    CHECK_EQ_INT(g_Video->pages[0][640 + 625], 0);
    Draw_Text(nullptr, 0, 0, 0, 12, false);
    Arena_Free(&arena);
}

TEST(normal_text_keeps_hidden_tail_and_negative_top_wrapping)
{
    ARENA arena;
    Arena_Create(&arena, "normal text address test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    const TEXT_GLYPH glyph = { { 0x8000, 0, 0x8000 }, 16 };
    Video_AccessPage(1);
    Draw_Text(&glyph, 1, 4, 400, 3, false);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_VISIBLE_SIZE + 4], 3);
    Draw_Text(&glyph, 1, 4, -1, 6, false);
    CHECK_EQ_INT(g_Video->pages[1][(VIDEO_PLANE_SIZE - 80) * 8 + 4], 6);
    CHECK_EQ_INT(g_Video->pages[1][640 + 4], 6);
    CHECK_EQ_INT(g_Video->pages[0][640 + 4], 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Arena_Free(&arena);
}

TEST(stubbed_scene_composes_background_sprites_text_and_scanout_on_either_page)
{
    for (uint8_t page = 0; page < 2; page++) {
        ARENA arena;
        Arena_Create(&arena, "composed graphics scene", 1024 * 1024);
        Video_Init(Arena_Allocator(&arena));
        TestVideo_Fill(1 - page, 6);

        Draw_ClipReset();

        Video_AccessPage(page);
        Video_ShowPage(page);
        Draw_BoxFill(g_DrawClip, 0, 0, 639, 399, 2);
        Draw_BoxFill(g_DrawClip, 64, 64, 127, 127, 4);

        PATTERN_BANK patterns;
        Patterns_Init(&patterns, Arena_Allocator(&arena));
        uint8_t pixels[256];
        for (size_t y = 0; y < 16; y++) {
            for (size_t x = 0; x < 16; x++) {
                pixels[y * 16 + x] = x >= y ? 9 : 0;
            }
        }
        CHECK(Result_Ignore(Patterns_Put(&patterns, 0, 16, 16, pixels, 0)));
        Draw_SpriteRect(&patterns.entries[0], 80, 80);
        TEXT_GLYPH glyph = { .advance = 16 };
        for (size_t y = 0; y < 16; y++) {
            glyph.rows[y] = (uint16_t)(0x8000u >> y);
        }
        Draw_Text(&glyph, 1, 88, 88, 15, false);
        Draw_BoxFill(g_DrawClip, 92, 92, 93, 93, 3);

        uint8_t *const screen = Arena_Alloc(&arena, VIDEO_VISIBLE_SIZE);
        Video_ScrollUp(399);
        Video_Scanout(screen, 640, m_Palette);
        for (size_t y = 0; y < 400; y++) {
            const size_t world_y = (y + 399) % 400;
            for (size_t x = 0; x < 640; x++) {
                uint8_t expected = 2;
                if (x >= 64 && x <= 127 && world_y >= 64 && world_y <= 127) {
                    expected = 4;
                }
                if (x >= 80 && x < 96 && world_y >= 80 && world_y < 96
                    && x - 80 >= world_y - 80) {
                    expected = 9;
                }
                if (x >= 88 && x < 104 && world_y >= 88 && world_y < 104
                    && x - 88 == world_y - 88) {
                    expected = 15;
                }
                if (x >= 92 && x <= 93 && world_y >= 92 && world_y <= 93) {
                    expected = 3;
                }
                CHECK_EQ_INT(screen[y * 640 + x], expected);
            }
        }

        Text_InitRam();
        TEXT_GLYPH gaiji[256] = {};
        gaiji[1].rows[0] = 0xffff;
        Text_SetGaiji(gaiji);
        Text_PutGaiji(0, 0, 1, 0xe1);
        Text_Scanout(screen, 640);
        for (size_t x = 0; x < 16; x++) {
            CHECK_EQ_INT(screen[x], 8);
        }
        CHECK_EQ_INT(screen[16], 0);
        CHECK_EQ_INT(screen[640], 0);
        CHECK_EQ_INT(g_Video->drawing_page, page);
        CHECK_EQ_INT(g_Video->visible_page, page);
        for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
            CHECK_EQ_INT(g_Video->pages[1 - page][i], 6);
        }
        Arena_Free(&arena);
    }
}

TEST(circle_dots_keep_alignment_and_hidden_rows_without_clipping_or_rolling)
{
    ARENA arena;
    Arena_Create(&arena, "circle dots", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ClipReset();

    Video_AccessPage(1);
    Video_ShowPage(0);
    for (uint8_t size = 0; size <= 5; size++) {
        for (int shift = 0; shift < 8; shift++) {
            TestVideo_Fill(0, 5);
            TestVideo_Fill(1, 3);
            const int left = 32 + shift;
            Draw_Square(left, 399, size, 14);
            for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
                const size_t x = pixel % VIDEO_WIDTH;
                const size_t y = pixel / VIDEO_WIDTH;
                const bool covered = x >= (size_t)left
                    && x < (size_t)left + size && y >= 399
                    && y < (size_t)(399 + size);
                CHECK_EQ_INT(g_Video->pages[1][pixel], covered ? 14 : 3);
                CHECK_EQ_INT(g_Video->pages[0][pixel], 5);
            }
            CHECK_EQ_INT(g_Video->drawing_page, 1);
            CHECK_EQ_INT(g_Video->visible_page, 0);
        }
    }
    Arena_Free(&arena);
}

TEST(circle_dot_word_wraps_before_the_row_address)
{
    ARENA arena;
    Arena_Create(&arena, "circle dot alias", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    TestVideo_Fill(0, 15);
    Draw_Square(-8, 0, 1, 2);
    CHECK_EQ_INT(Video_ReadPlaneByte(0, 0, 32767), 127);
    CHECK_EQ_INT(Video_ReadPlaneByte(0, 1, 32767), 255);
    CHECK_EQ_INT(Video_ReadPlaneByte(0, 2, 32767), 127);
    CHECK_EQ_INT(Video_ReadPlaneByte(0, 2, 0), 255);
    Arena_Free(&arena);
}

TEST(circle_dot_keeps_neighbors_with_an_empty_second_mask)
{
    ARENA arena;
    Arena_Create(&arena, "circle dot masked write", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_Square(7, 0, 1, 1);
    for (size_t x = 0; x < 17; x++) {
        CHECK_EQ_INT(g_Video->pages[0][x], x == 7 ? 1 : 0);
    }
    Arena_Free(&arena);
}

TEST(circle_outline_keeps_the_clipped_bottom_edge_rule)
{
    ARENA arena;
    Arena_Create(&arena, "circle drawing test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ClipSetSummonArea();

    Video_AccessPage(1);
    const MATH16_VECTOR center = { 224, 318 };
    Draw_Circle(g_DrawClip, center, 0, 13);
    CHECK_EQ_INT(g_Video->pages[1][318 * 640 + 224], 0);
    Draw_Circle(g_DrawClip, center, 2, 13);
    CHECK_EQ_INT(g_Video->pages[1][320 * 640 + 224], 13);
    CHECK_EQ_INT(g_Video->pages[1][316 * 640 + 224], 13);
    CHECK_EQ_INT(g_Video->pages[1][318 * 640 + 224], 0);
    TestVideo_Fill(1, 0);
    // Still the SummonArea clip from above; draw on its left edge instead
    // of narrowing the clip to the old x, since the game never sets the
    // clip to an arbitrary left bound: Draw_Circle's bounding-box check
    // (left > clip->right || ... || relative left < clip->left) trips the
    // same way either side of the comparison.
    const MATH16_VECTOR edge = { 32, 318 };
    Draw_Circle(g_DrawClip, edge, 2, 13);
    CHECK_EQ_INT(g_Video->pages[1][320 * 640 + 32], 0);
    CHECK_EQ_INT(g_Video->pages[1][316 * 640 + 32], 13);
    CHECK_EQ_INT(g_Video->pages[1][318 * 640 + 34], 13);
    CHECK_EQ_INT(g_Video->pages[1][318 * 640 + 30], 0);
    CHECK_EQ_INT(g_Video->pages[0][316 * 640 + 32], 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Arena_Free(&arena);
}

TEST(zero_radius_circle_fill_uses_a_byte_write_and_larger_discs_use_lines)
{
    ARENA arena;
    Arena_Create(&arena, "circle fill test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Draw_ClipSetPlayfield();

    TestVideo_Fill(0, 5);
    const MATH16_VECTOR point = { 225, 200 };
    Draw_CircleFill(g_DrawClip, point, 0, 10);
    for (int x = 223; x <= 232; x++) {
        CHECK_EQ_INT(g_Video->pages[0][200 * 640 + x], x == 225 ? 10 : 5);
    }
    TestVideo_Fill(0, 5);
    const MATH16_VECTOR center = { 224, 200 };
    Draw_CircleFill(g_DrawClip, center, 150, 3);
    CHECK_EQ_INT(g_Video->pages[0][200 * 640 + 224], 3);
    CHECK_EQ_INT(g_Video->pages[0][50 * 640 + 224], 3);
    CHECK_EQ_INT(g_Video->pages[0][350 * 640 + 224], 3);
    CHECK_EQ_INT(g_Video->pages[0][200 * 640 + 73], 5);
    CHECK_EQ_INT(g_Video->pages[1][200 * 640 + 224], 0);
    Arena_Free(&arena);
}
