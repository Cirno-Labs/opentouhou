#include "tests/test.h"
#include "tests/th02/th02_video.h"
#include "th02/display/draw.h"
#include "th02/display/video.h"

#include "core/base/arena.h"
#include "core/base/memory.h"

#include <string.h>

static GFX_COLOR m_Palette[16];

static void M_Init(ARENA *const arena)
{
    Arena_Create(arena, "TH02 video test", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
}

static uint8_t M_Index(const size_t pixel)
{
    return (uint8_t)((pixel / 640 + pixel / 16 + pixel % 13) & 15);
}

TEST(initializes_independent_pages_and_opaque_black_palette)
{
    ARENA arena;
    M_Init(&arena);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->first_lines, 400);
    CHECK_EQ_INT(g_Video->first_address, 0);
    CHECK_EQ_INT(g_Video->second_address, 0);
    CHECK(g_Video->pages[0] != g_Video->pages[1]);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 0);
        CHECK_EQ_INT(g_Video->pages[1][i], 0);
    }
    for (size_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video->palette[i].red, 0);
        CHECK_EQ_INT(g_Video->palette[i].green, 0);
        CHECK_EQ_INT(g_Video->palette[i].blue, 0);
        CHECK_EQ_INT(g_Video->palette[i].alpha, 255);
    }
    Video_AccessPage(255);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Video_ShowPage(3);
    Video_AccessPage(2);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    Arena_Free(&arena);
}

TEST(clear_and_page_copy_preserve_hidden_tails_and_display_state)
{
    ARENA arena;
    M_Init(&arena);
    TestVideo_Fill(0, 3);
    TestVideo_Fill(1, 12);
    Video_AccessPage(1);
    Video_ShowPage(1);
    Video_SetSplit(100, 123, 456);
    Video_SetDac(0, 1, 2, 3);
    Video_Clear();
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 3);
        CHECK_EQ_INT(g_Video->pages[1][i], i < VIDEO_VISIBLE_SIZE ? 0 : 12);
    }
    Video_CopyPage(3);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[1][i], i < VIDEO_VISIBLE_SIZE ? 3 : 12);
    }
    TestVideo_Set(1, 0, 7, VIDEO_VISIBLE_SIZE);
    Video_CopyPage(2);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], i < VIDEO_VISIBLE_SIZE ? 7 : 3);
    }
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 100);
    CHECK_EQ_INT(g_Video->first_address, 123);
    CHECK_EQ_INT(g_Video->second_address, 456);
    CHECK_EQ_INT(g_Video->palette[0].red, 17);
    Arena_Free(&arena);
}

TEST(plane_byte_writes_preserve_other_planes_on_both_pages)
{
    ARENA arena;
    M_Init(&arena);
    const uint16_t offsets[] = { 0, 1, 79, 80, 31999, 32000, 32767 };
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        for (uint8_t plane = 0; plane < 4; plane++) {
            for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
                const uint16_t offset = offsets[i];
                TestVideo_Set(page, (uint32_t)offset * 8, 15, 8);
                for (unsigned value = 0; value < 256; value++) {
                    Video_WritePlaneByte(plane, offset, value);
                    CHECK_EQ_INT(
                        Video_ReadPlaneByte(page + 2, plane, offset), value);
                    for (uint8_t other = 0; other < 4; other++) {
                        if (other != plane) {
                            CHECK_EQ_INT(
                                Video_ReadPlaneByte(page, other, offset), 255);
                        }
                    }
                }
            }
        }
    }
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Arena_Free(&arena);
}

TEST(masked_bytes_set_only_their_pixels)
{
    ARENA arena;
    M_Init(&arena);
    Video_AccessPage(1);
    Video_WriteBits(VIDEO_PAGE_SIZE - 8, 0xff, 0, 9);
    Video_WriteBits(VIDEO_PAGE_SIZE - 8, 0x81, 0x0c, 2);
    Video_WriteBits(VIDEO_PAGE_SIZE - 8, 0x20, 0, 5);
    const uint8_t expected[8] = { 10, 9, 5, 9, 9, 9, 9, 10 };
    for (size_t x = 0; x < 8; x++) {
        CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 8 + x], expected[x]);
        CHECK_EQ_INT(g_Video->pages[0][VIDEO_PAGE_SIZE - 8 + x], 0);
    }
    Arena_Free(&arena);
}

TEST(circular_scroll_keeps_every_source_row_in_order)
{
    ARENA arena;
    M_Init(&arena);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        TestVideo_Set(1, i, M_Index(i), 1);
    }
    Video_ShowPage(1);
    uint8_t *const output = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    for (uint16_t top = 0; top < 400; top++) {
        Video_ScrollUp(top);
        CHECK_EQ_INT(g_Video->first_lines, 400 - top);
        CHECK_EQ_INT(g_Video->first_address, top * 40);
        CHECK_EQ_INT(g_Video->second_address, 0);
        Video_Scanout(output, VIDEO_WIDTH, m_Palette);
        for (size_t y = 0; y < 400; y++) {
            const size_t source = (y + top) % 400 * VIDEO_WIDTH;
            CHECK_EQ_INT(output[y * VIDEO_WIDTH], M_Index(source));
            CHECK_EQ_INT(output[y * VIDEO_WIDTH + 639], M_Index(source + 639));
        }
    }
    Mem_Free(output);
    Arena_Free(&arena);
}

TEST(split_horizontal_pan_reads_hidden_pixels_and_preserves_output_padding)
{
    ARENA arena;
    M_Init(&arena);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        TestVideo_Set(0, i, M_Index(i), 1);
    }
    Video_SetSplit(300, 100 * 40 + 1, 1);
    const size_t stride = VIDEO_WIDTH + 5;
    uint8_t *const output = Mem_Alloc(stride * VIDEO_HEIGHT);
    memset(output, 0xcc, stride * VIDEO_HEIGHT);
    Video_Scanout(output, stride, m_Palette);
    for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
        const size_t source = y < 300 //
            ? (y + 100) * VIDEO_WIDTH + 16
            : (y - 300) * VIDEO_WIDTH + 16;
        for (size_t x = 0; x < VIDEO_WIDTH; x++) {
            CHECK_EQ_INT(output[y * stride + x], M_Index(source + x));
        }
        for (size_t x = VIDEO_WIDTH; x < stride; x++) {
            CHECK_EQ_INT(output[y * stride + x], 0xcc);
        }
    }
    CHECK_EQ_INT(output[299 * stride + 639], M_Index(VIDEO_VISIBLE_SIZE + 15));
    Mem_Free(output);
    Arena_Free(&arena);
}

TEST(zero_length_and_out_of_range_scroll_keep_the_first_region_address)
{
    ARENA arena;
    M_Init(&arena);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        TestVideo_Set(0, i, M_Index(i), 1);
    }
    uint8_t *const output = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    const uint16_t tops[] = { 400, 401, UINT16_MAX };
    for (size_t i = 0; i < sizeof(tops) / sizeof(tops[0]); i++) {
        Video_ScrollUp(tops[i]);
        CHECK_EQ_INT(g_Video->first_lines, 0);
        CHECK_EQ_INT(g_Video->first_address, 16000);
        Video_Scanout(output, VIDEO_WIDTH, m_Palette);
        for (size_t pixel = 0; pixel < VIDEO_VISIBLE_SIZE; pixel++) {
            const size_t source =
                (VIDEO_VISIBLE_SIZE + pixel) % VIDEO_PAGE_SIZE;
            CHECK_EQ_INT(output[pixel], M_Index(source));
        }
    }
    Video_SetSplit(UINT16_MAX, UINT16_MAX, 0);
    CHECK_EQ_INT(g_Video->first_lines, 400);
    CHECK_EQ_INT(g_Video->first_address, UINT16_MAX);
    Video_Scanout(output, VIDEO_WIDTH, m_Palette);
    for (size_t pixel = 0; pixel < VIDEO_VISIBLE_SIZE; pixel++) {
        CHECK_EQ_INT(
            output[pixel],
            M_Index((UINT16_MAX * 16u + pixel) % VIDEO_PAGE_SIZE));
    }
    Mem_Free(output);
    Arena_Free(&arena);
}

TEST(dac_masks_raw_components_and_keeps_index_zero_opaque)
{
    ARENA arena;
    M_Init(&arena);
    for (uint8_t i = 0; i < 16; i++) {
        Video_SetDac(i, 0x10 + i, 0x2f - i, 0x85);
        CHECK_EQ_INT(g_Video->palette[i].red, i * 17);
        CHECK_EQ_INT(g_Video->palette[i].green, (15 - i) * 17);
        CHECK_EQ_INT(g_Video->palette[i].blue, 85);
        CHECK_EQ_INT(g_Video->palette[i].alpha, 255);
    }
    CHECK_EQ_INT(g_Video->first_lines, 400);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Arena_Free(&arena);
}

TEST(image_draw_rounds_width_and_x_and_wraps_at_screen_bottom)
{
    ARENA arena;
    M_Init(&arena);
    TestVideo_Fill(0, 7);
    TestVideo_Fill(1, 11);
    Video_AccessPage(1);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    Video_SetDac(3, 1, 2, 3);
    const CLIP clip = { 300, 0, 310, 399 };
    const uint8_t pixels[30] = {
        0,  1,  2,  3, 4, 5,  6,  7,  8,  9,  8,  9, 10, 11, 12,
        13, 14, 15, 0, 1, 15, 14, 13, 12, 11, 10, 9, 8,  7,  6,
    };
    Video_PutImage8(&clip, pixels, 10, 3, 15, 399);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 7);
        uint8_t expected = 11;
        const size_t y = i / 640;
        const size_t x = i % 640;
        if (x >= 8 && x < 16 && (y == 399 || y < 2)) {
            const size_t row = y == 399 ? 0 : y + 1;
            expected = pixels[row * 10 + x - 8];
        }
        CHECK_EQ_INT(g_Video->pages[1][i], expected);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 456);
    CHECK_EQ_INT(g_Video->second_address, 789);
    CHECK_EQ_INT(g_Video->palette[3].red, 17);
    CHECK_EQ_INT(g_Video->palette[3].green, 34);
    CHECK_EQ_INT(g_Video->palette[3].blue, 51);
    Arena_Free(&arena);
}

TEST(image_draw_clips_y_and_screen_right_and_accepts_empty_images)
{
    ARENA arena;
    M_Init(&arena);
    uint8_t pixels[16 * 403];
    for (size_t row = 0; row < 403; row++) {
        memset(pixels + row * 16, row & 15, 16);
    }
    const CLIP clip = { 100, 1, 200, 2 };
    Video_PutImage8(&clip, pixels, 16, 403, 639, 399);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        const size_t y = i / 640;
        const size_t x = i % 640;
        const uint8_t expected =
            x >= 632 && (y == 1 || y == 2) ? ((y == 1 ? 402 : 3) & 15) : 0;
        CHECK_EQ_INT(g_Video->pages[0][i], expected);
    }
    uint8_t before[VIDEO_PAGE_SIZE];
    memcpy(before, g_Video->pages[0], sizeof(before));
    Video_PutImage8(&clip, nullptr, 0, 10, 0, 0);
    Video_PutImage8(&clip, nullptr, 16, 0, 0, 0);
    Video_PutImage8(&clip, nullptr, 6, 10, 0, 0);
    Video_PutImage8(&clip, nullptr, 16, 10, 640, 0);
    CHECK(memcmp(before, g_Video->pages[0], sizeof(before)) == 0);
    Arena_Free(&arena);
}

TEST(rect_restore_rounds_coordinates_and_reaches_hidden_rows_without_rolling)
{
    ARENA arena;
    M_Init(&arena);
    TestVideo_Fill(0, 9);
    TestVideo_Fill(1, 6);
    Video_AccessPage(1);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    Video_RestoreRect16(15, 398, 31, 4);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        const size_t y = i / 640;
        const size_t x = i % 640;
        CHECK_EQ_INT(
            g_Video->pages[0][i],
            y >= 398 && y < 402 && x >= 8 && x < 24 ? 6 : 9);
        CHECK_EQ_INT(g_Video->pages[1][i], 6);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 456);
    CHECK_EQ_INT(g_Video->second_address, 789);
    Arena_Free(&arena);
}

TEST(rect_restore_preserves_empty_page_selection_and_raw_negative_x_carry)
{
    ARENA arena;
    M_Init(&arena);
    TestVideo_Fill(0, 9);
    TestVideo_Fill(1, 6);
    Video_AccessPage(1);
    Video_RestoreRect16(0, 0, 15, 10);
    Video_RestoreRect16(0, 0, -16, 10);
    Video_RestoreRect16(0, 0, 16, 0);
    Video_RestoreRect16(0, 410, 16, 1);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 9);
    }
    Video_RestoreRect16(-1, 1, 16, 1);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], i >= 632 && i < 648 ? 6 : 9);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    Arena_Free(&arena);
}

TEST(rect_restore_skips_negative_row_offsets_and_keeps_plane_aliases)
{
    ARENA arena;
    M_Init(&arena);
    TestVideo_Fill(0, 9);
    TestVideo_Fill(1, 6);
    Video_RestoreRect16(376, 409, 16, 2);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(
            g_Video->pages[0][i],
            i < 8 //
                ? 15
                : i >= VIDEO_PAGE_SIZE - 8 //
                    ? 6
                    : 9);
    }
    TestVideo_Fill(0, 9);
    Video_RestoreRect16(0, -1, 16, 2);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], i < 16 ? 6 : 9);
    }
    Arena_Free(&arena);
}

TEST(tile_put_stores_only_blue_and_red_into_the_next_planes_past_the_end)
{
    ARENA arena;
    M_Init(&arena);
    TestVideo_Fill(0, 0xf0);
    uint8_t pixels[256];
    for (size_t i = 0; i < sizeof(pixels); i++) {
        pixels[i] = (uint8_t)(i & 15);
    }
    Video_PutTile16(pixels, 8, 410);
    for (size_t row = 0; row < 16; row++) {
        const size_t offset = ((410 + row) * 80 + 1 - VIDEO_PLANE_SIZE) * 8;
        for (size_t x = 0; x < 16; x++) {
            CHECK_EQ_INT(
                g_Video->pages[0][offset + x],
                0xf0 | ((pixels[row * 16 + x] & 3) << 1));
        }
    }
    Video_PutTile16(pixels, 8, 16);
    CHECK(memcmp(g_Video->pages[0] + 16 * 640 + 8, pixels, 16) == 0);
    Arena_Free(&arena);
}

TEST(rect_copy_moves_overlapping_rows_as_if_through_a_buffer)
{
    ARENA arena;
    M_Init(&arena);
    for (uint32_t y = 0; y < 8; y++) {
        TestVideo_Set(0, y * 640 + 16, (uint8_t)y, 8);
        TestVideo_Set(1, y * 640 + 16, (uint8_t)(y + 8), 8);
    }
    Video_CopyRect(0, 16, 0, 8, 6, 16, 2);
    for (uint32_t y = 2; y < 8; y++) {
        CHECK_EQ_INT(g_Video->pages[0][y * 640 + 16], y - 2);
    }
    Video_CopyRect(0, 16, 2, 8, 6, 12, 0);
    for (uint32_t y = 0; y < 6; y++) {
        CHECK_EQ_INT(g_Video->pages[0][y * 640 + 12], y);
        CHECK_EQ_INT(g_Video->pages[0][y * 640 + 19], y);
    }
    Video_CopyRect(1, 16, 0, 8, 8, 16, 0);
    for (uint32_t y = 0; y < 8; y++) {
        CHECK_EQ_INT(g_Video->pages[0][y * 640 + 23], y + 8);
    }
    Arena_Free(&arena);
}

TEST(word_copy_swaps_bytes_across_parity_and_masks_planes)
{
    ARENA arena;
    M_Init(&arena);
    for (uint32_t i = 0; i < 16; i++) {
        TestVideo_Set(0, 80 + i, (uint8_t)i, 1);
    }
    TestVideo_Set(0, 1608, 0x37, 16);
    Video_CopyWord(201, 10, 0x07, 0x08);
    for (uint32_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video->pages[0][1608 + i], 0x07 | ((i ^ 8) & 8));
    }
    Video_CopyWord(300, 10, 0, 255);
    CHECK(memcmp(g_Video->pages[0] + 2400, g_Video->pages[0] + 80, 16) == 0);
    Arena_Free(&arena);
}

TEST(copy_latch_keeps_the_last_word_read_in_destination_byte_order)
{
    ARENA arena;
    M_Init(&arena);
    for (uint32_t i = 0; i < 24; i++) {
        TestVideo_Set(0, 80 + i, (uint8_t)i, 1);
    }
    Video_CopyWord(300, 10, 0, 255);
    Video_CopyWord(400, 11, 255, 0);
    for (uint32_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video->copy_latch[i], 8 + (i ^ 8));
    }
    Video_WriteCopyLatch(500);
    Video_WriteCopyLatch(601);
    for (uint32_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video->pages[0][4000 + i], g_Video->copy_latch[i]);
        CHECK_EQ_INT(g_Video->pages[0][4808 + i], g_Video->copy_latch[i ^ 8]);
    }
    Arena_Free(&arena);
}

TEST(mask_restore_copies_only_set_pixels_from_page_one)
{
    ARENA arena;
    M_Init(&arena);
    TestVideo_Fill(1, 9);
    uint16_t rows[16] = { 0 };
    rows[0] = 0x8001;
    rows[15] = 0x0100;
    Video_RestoreMask16(rows, 32, 48);
    CHECK_EQ_INT(g_Video->pages[0][48 * 640 + 32], 9);
    CHECK_EQ_INT(g_Video->pages[0][48 * 640 + 33], 0);
    CHECK_EQ_INT(g_Video->pages[0][48 * 640 + 47], 9);
    CHECK_EQ_INT(g_Video->pages[0][63 * 640 + 39], 9);
    CHECK_EQ_INT(g_Video->pages[0][63 * 640 + 40], 0);
    Arena_Free(&arena);
}
