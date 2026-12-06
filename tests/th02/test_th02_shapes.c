#include "tests/test.h"
#include "tests/th02/th02_video.h"
#include "th02/display/draw.h"
#include "th02/display/video.h"

#include "core/base/arena.h"

#include <string.h>

TEST(rmw_orders_endpoints_and_clips_inclusive_edges)
{
    ARENA arena;
    Arena_Init(&arena, "GRCG test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();
    const CLIP clip = { 5, 7, 13, 8 };

    Draw_BoxFill(&clip, 20, 20, 0, 0, 7);
    for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
        const size_t x = pixel % VIDEO_WIDTH;
        const size_t y = pixel / VIDEO_WIDTH;
        CHECK_EQ_INT(
            g_Video->pages[0][pixel],
            x >= 5 && x <= 13 && y >= 7 && y <= 8 ? 7 : 0);
    }
    Arena_Free(&arena);
}

TEST(color_writes_replace_only_the_masked_edge_pixels)
{
    ARENA arena;
    Arena_Init(&arena, "GRCG test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();

    TestVideo_Fill(0, 2);
    Draw_BoxFill(g_DrawClip, 5, 0, 5, 0, 1);
    for (size_t x = 0; x < 17; x++) {
        CHECK_EQ_INT(g_Video->pages[0][x], x == 5 ? 1 : 2);
    }
    Arena_Free(&arena);
}

TEST(relative_coordinate_overflow_and_the_drawing_page_are_preserved)
{
    ARENA arena;
    Arena_Init(&arena, "GRCG test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();
    const CLIP clip = { 32, 0, 447, 399 };

    Draw_BoxFill(&clip, INT16_MIN, 0, 639, 0, 15);
    CHECK_EQ_INT(g_Video->pages[0][32], 0);
    Video_AccessPage(1);
    Draw_BoxFill(&clip, 32, 0, 39, 0, 1);
    CHECK_EQ_INT(Video_ReadPlaneByte(1, 0, 4), 0xff);
    CHECK_EQ_INT(Video_ReadPlaneByte(1, 1, 4), 0);
    CHECK_EQ_INT(g_Video->pages[0][32], 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Arena_Free(&arena);
}

TEST(rounded_corners_follow_original_integer_circle_rows)
{
    ARENA arena;
    Arena_Init(&arena, "GRCG round test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();

    Draw_RoundBoxFill(g_DrawClip, 16, 16, 32, 32, 8, 7);
    const size_t inset[17] = {
        6, 4, 3, 2, 1, 1, 0, 0, 0, 0, 0, 1, 1, 2, 3, 4, 6,
    };
    for (size_t y = 0; y < 48; y++) {
        for (size_t x = 0; x < 48; x++) {
            const bool covered = y >= 16 && y <= 32 && x >= 16 + inset[y - 16]
                && x <= 32 - inset[y - 16];
            CHECK_EQ_INT(g_Video->pages[0][y * 640 + x], covered ? 7 : 0);
        }
    }
    Arena_Free(&arena);
}

TEST(rounded_panels_clamp_radius_order_endpoints_and_preserve_other_page)
{
    ARENA arena;
    Arena_Init(&arena, "GRCG radius test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();
    const CLIP clip = { 5, 7, 13, 8 };

    TestVideo_Fill(0, 6);
    TestVideo_Fill(1, 2);
    Video_AccessPage(1);
    Draw_RoundBoxFill(&clip, 13, 9, 5, 7, UINT16_MAX, 1);
    CHECK_EQ_INT(Video_ReadPlaneByte(1, 0, 7 * 80), 0x07);
    CHECK_EQ_INT(Video_ReadPlaneByte(1, 0, 8 * 80), 0x07);
    Draw_RoundBoxFill(&clip, 0, 0, 20, 20, 0, 1);
    for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
        const size_t x = pixel % 640;
        const size_t y = pixel / 640;
        const bool covered = x >= 5 && x <= 13 && y >= 7 && y <= 8;
        CHECK_EQ_INT(g_Video->pages[1][pixel], covered ? 1 : 2);
        CHECK_EQ_INT(g_Video->pages[0][pixel], 6);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Arena_Free(&arena);
}

TEST(lines_use_half_unit_rounding_in_both_directions)
{
    ARENA arena;
    Arena_Init(&arena, "GRCG lines", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();

    const int16_t offsets[][2] = {
        { 0, 0 }, { 1, 1 }, { 2, 1 }, { 3, 2 }, { 4, 2 },
    };
    for (int axis = 0; axis < 2; axis++) {
        for (int direction = -1; direction <= 1; direction += 2) {
            for (int reversed = 0; reversed < 2; reversed++) {
                TestVideo_Fill(1, 0);
                Video_AccessPage(1);
                const int16_t x = 20 + (axis == 0 ? 4 : 2);
                const int16_t y = 20 + direction * (axis == 0 ? 2 : 4);
                const MATH16_VECTOR start = { 20, 20 };
                const MATH16_VECTOR end = { x, y };
                const MATH16_VECTOR from = reversed ? end : start;
                const MATH16_VECTOR to = reversed ? start : end;
                Draw_Line(g_DrawClip, from, to, 5);
                for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
                    bool covered = false;
                    for (size_t point = 0; point < ARRAY_SIZE(offsets);
                         point++) {
                        const size_t px = 20 + offsets[point][axis];
                        const size_t py =
                            20 + direction * offsets[point][1 - axis];
                        covered |= i == py * VIDEO_WIDTH + px;
                    }
                    CHECK_EQ_INT(g_Video->pages[1][i], covered ? 5 : 0);
                    CHECK_EQ_INT(g_Video->pages[0][i], 0);
                }
                CHECK_EQ_INT(g_Video->drawing_page, 1);
            }
        }
    }
    Arena_Free(&arena);
}

TEST(vertical_lines_clip_to_inclusive_rows)
{
    ARENA arena;
    Arena_Init(&arena, "GRCG vertical lines", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    const CLIP clip = { 3, 7, 10, 9 };
    TestVideo_Fill(0, 3);
    Draw_VLine(&clip, 5, 20, -2, 2);
    Draw_VLine(&clip, 2, 7, 9, 2);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        const size_t x = i % VIDEO_WIDTH;
        const size_t y = i / VIDEO_WIDTH;
        CHECK_EQ_INT(g_Video->pages[0][i], x == 5 && y >= 7 && y <= 9 ? 2 : 3);
    }
    Arena_Free(&arena);
}

TEST(line_points_and_shallow_lines_touch_only_their_pixels)
{
    ARENA arena;
    Arena_Init(&arena, "GRCG line write widths", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();
    TestVideo_Fill(0, 3);
    const MATH16_VECTOR point = { 5, 1 };
    const MATH16_VECTOR from = { 5, 2 };
    const MATH16_VECTOR to = { 6, 2 };
    Draw_Line(g_DrawClip, point, point, 2);
    Draw_Line(g_DrawClip, from, to, 2);
    for (size_t x = 0; x < 24; x++) {
        CHECK_EQ_INT(g_Video->pages[0][640 + x], x == 5 ? 2 : 3);
        CHECK_EQ_INT(g_Video->pages[0][1280 + x], x == 5 || x == 6 ? 2 : 3);
    }
    Arena_Free(&arena);
}

// Deleted: tdw_lines_and_filled_circles_write_whole_addressed_bytes pinned
// Draw_CircleFill's TDW byte-write path against grcg mode 0x8e
// (high nibble 0x80), a value no public Draw_Charger* setter ever
// produces (ASSERT-only, decomp-fidelity dead code as far as the public
// API goes).

TEST(rectangles_keep_inclusive_clip_endpoints_and_untouched_storage)
{
    const MATH16_VECTOR vertices[2][4] = {
        { { 4, 4 }, { 36, 4 }, { 36, 24 }, { 4, 24 } },
        { { 4, 24 }, { 36, 24 }, { 36, 4 }, { 4, 4 } },
    };
    for (size_t winding = 0; winding < 2; winding++) {
        TestVideo_Init();
        TestVideo_Fill(0, 6);
        TestVideo_Fill(1, 6);
        Video_AccessPage(1);
        Video_ShowPage(0);
        const CLIP clip = { 9, 8, 30, 20 };

        Draw_Polygon(&clip, vertices[winding], 4, 1, DRAW_OR);
        for (size_t index = 0; index < VIDEO_PAGE_SIZE; index++) {
            const size_t x = index % 640;
            const size_t y = index / 640;
            const bool inside = x >= 9 && x <= 30 && y >= 8 && y <= 20;
            CHECK_EQ_INT(g_Video->pages[0][index], 6);
            CHECK_EQ_INT(g_Video->pages[1][index], inside ? 7 : 6);
        }
        CHECK_EQ_INT(g_Video->drawing_page, 1);
        CHECK_EQ_INT(g_Video->visible_page, 0);
        TestVideo_Free();
    }
}

TEST(clipping_at_a_vertex_keeps_the_zero_height_segment_side_effect)
{
    TestVideo_Init();
    const CLIP clip = { 0, 8, 63, 31 };
    const MATH16_VECTOR vertices[] = { { 16, 0 }, { 32, 8 }, { 0, 16 } };

    Draw_Polygon(&clip, vertices, 3, 1, DRAW_OR);
    CHECK_EQ_INT(g_Video->pages[0][8 * 640 + 6], 0);
    CHECK_EQ_INT(g_Video->pages[0][8 * 640 + 7], 1);
    CHECK_EQ_INT(g_Video->pages[0][8 * 640 + 32], 1);
    CHECK_EQ_INT(g_Video->pages[0][8 * 640 + 33], 0);
    CHECK_EQ_INT(g_Video->pages[0][9 * 640 + 5], 0);
    CHECK_EQ_INT(g_Video->pages[0][9 * 640 + 6], 1);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640], 1);
    CHECK_EQ_INT(g_Video->pages[0][17 * 640], 0);
    TestVideo_Free();
}

TEST(replace_and_or_blends_mask_the_span_edges)
{
    TestVideo_Init();

    Draw_ClipReset();
    const MATH16_VECTOR line[] = { { 2, 10 }, { 4, 10 } };

    TestVideo_Fill(0, 10);
    Draw_Polygon(g_DrawClip, line, 2, 5, DRAW_REPLACE);
    for (size_t x = 0; x < 32; x++) {
        CHECK_EQ_INT(
            g_Video->pages[0][10 * 640 + x], x >= 2 && x <= 4 ? 5 : 10);
    }
    TestVideo_Fill(0, 10);
    Draw_Polygon(g_DrawClip, line, 2, 5, DRAW_OR);
    for (size_t x = 0; x < 32; x++) {
        CHECK_EQ_INT(
            g_Video->pages[0][10 * 640 + x], x >= 2 && x <= 4 ? 15 : 10);
    }
    TestVideo_Free();
}

TEST(coarse_rejection_preserves_pages_and_the_vertex_list)
{
    TestVideo_Init();
    TestVideo_Fill(0, 11);
    TestVideo_Fill(1, 11);

    Draw_ClipReset();

    const MATH16_VECTOR vertices[] = {
        { -120, 10 },
        { -20, 40 },
        { -20, 100 },
        { -120, 130 },
    };
    MATH16_VECTOR before[4];
    memcpy(before, vertices, sizeof(before));
    Draw_Polygon(g_DrawClip, vertices, 4, 0, DRAW_REPLACE);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE * 2; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 11);
    }
    CHECK(memcmp(vertices, before, sizeof(before)) == 0);
    TestVideo_Free();
}
