#include "tests/test.h"
#include "tests/test_allocator.h"
#include "th05/display/video.h"

static GFX_COLOR m_Palette[16];

static uint8_t M_Index(const size_t index)
{
    return (uint8_t)((index * 7 + index / 997 + (index >> 3)) & 15);
}

TEST(video_owns_and_releases_both_pages_and_the_snapshot)
{
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    for (size_t run = 0; run < 2; run++) {
        Video_Init(&memory.allocator);
        CHECK_EQ_INT(
            memory.live_bytes, VIDEO_PAGE_SIZE * 2 + VIDEO_VISIBLE_SIZE);
        CHECK_EQ_INT(g_Video->pages[0][0], 0);
        CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 1], 0);
        Video_AccessPage(3);
        Video_ShowPage(2);
        CHECK_EQ_INT(g_Video->drawing_page, 1);
        CHECK_EQ_INT(g_Video->visible_page, 0);
        Video_Shutdown();
        Video_Shutdown();
        CHECK(g_Video->pages[0] == nullptr);
        CHECK_EQ_INT(memory.live_blocks, 0);
        CHECK_EQ_INT(memory.size_errors, 0);
    }
}

TEST(plane_bytes_preserve_other_bits_and_hidden_tails)
{
    Video_Init(&g_HeapAllocator);
    for (uint8_t plane = 0; plane < 4; plane++) {
        Video_AccessPage(1);
        for (uint16_t value = 0; value < 256; value++) {
            for (size_t bit = 0; bit < 8; bit++) {
                Video_WritePixel(32767 * 8 + bit, 0, 15);
            }
            Video_WritePlaneByte(plane, 32767, (uint8_t)value);
            CHECK_EQ_INT(Video_ReadPlaneByte(1, plane, 32767), value);
            CHECK_EQ_INT(Video_ReadPlaneByte(0, plane, 32767), 0);
            for (uint8_t other = 0; other < 4; other++) {
                if (other != plane) {
                    CHECK_EQ_INT(Video_ReadPlaneByte(1, other, 32767), 255);
                }
            }
        }
    }
    Video_Clear();
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_VISIBLE_SIZE], 0);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 1], 15);
    Video_AccessPage(0);
    Video_WritePixel(VIDEO_PAGE_SIZE - 1, 0, 3);
    Video_CopyPage(0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_PAGE_SIZE - 1], 3);
    Video_WritePixel(0, 0, 0xff);
    Video_WritePixel(0, 0xf6, 0x20);
    CHECK_EQ_INT(g_Video->pages[0][0], 6);
    Video_Shutdown();
}

TEST(pixel_runs_and_masked_bytes_write_the_drawing_page)
{
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    for (uint32_t x = 0; x < 16; x++) {
        Video_WritePixel(640 + x, 0, (uint8_t)x);
    }
    for (uint32_t x = 0; x < 8; x++) {
        Video_WritePixel(VIDEO_PAGE_SIZE - 8 + x, 0, (uint8_t)(15 - x));
    }
    Video_CopyPixels(0, 640, 16);
    for (uint32_t x = 0; x < 16; x++) {
        CHECK_EQ_INT(g_Video->pages[1][x], x);
        CHECK_EQ_INT(g_Video->pages[0][x], 0);
    }
    // The source runs past the tail into the start of the page.
    Video_CopyPixels(VIDEO_PAGE_SIZE + 100, VIDEO_PAGE_SIZE - 8, 16);
    for (uint32_t x = 0; x < 8; x++) {
        CHECK_EQ_INT(g_Video->pages[1][100 + x], 15 - x);
        CHECK_EQ_INT(g_Video->pages[1][108 + x], x);
    }
    // The mask picks the pixels, bit 7 the leftmost.
    Video_WriteBits(200, 0xa1, 0, 9);
    Video_WriteBits(200, 0x81, 0x0c, 2);
    for (uint32_t x = 0; x < 8; x++) {
        const uint8_t expected = x == 0 || x == 7 ? 10 : x == 2 ? 9 : 0;
        CHECK_EQ_INT(g_Video->pages[1][200 + x], expected);
    }
    Video_Shutdown();
}

TEST(scroll_split_zero_run_and_plane_wrap)
{
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    uint8_t *const expected = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    const size_t stride = VIDEO_WIDTH + 7;
    uint8_t *const output = Mem_Alloc(stride * VIDEO_HEIGHT);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        Video_WritePixel(i, 0, M_Index(i));
    }
    Video_ShowPage(1);
    Video_AccessPage(0);
    const uint16_t tops[] = { 0, 1, 16, 399, 400, 401, UINT16_MAX };
    for (size_t i = 0; i < sizeof(tops) / sizeof(*tops); i++) {
        const uint16_t top = tops[i] < 400 ? tops[i] : 400;
        Video_ScrollUp(tops[i]);
        CHECK_EQ_INT(g_Video->scroll, top);
        const VIDEO before = *g_Video;
        memset(output, 0xcc, stride * VIDEO_HEIGHT);
        Video_Scanout(output, stride, m_Palette);
        CHECK(memcmp(&before, g_Video, sizeof(before)) == 0);
        for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
            for (size_t x = 0; x < VIDEO_WIDTH; x++) {
                const size_t index = top == 400
                    ? (VIDEO_VISIBLE_SIZE + y * VIDEO_WIDTH + x)
                        % VIDEO_PAGE_SIZE
                    : ((y + top) % 400) * VIDEO_WIDTH + x;
                expected[y * VIDEO_WIDTH + x] = M_Index(index);
            }
            CHECK(
                memcmp(
                    output + y * stride, expected + y * VIDEO_WIDTH,
                    VIDEO_WIDTH)
                == 0);
            for (size_t x = VIDEO_WIDTH; x < stride; x++) {
                CHECK_EQ_INT(output[y * stride + x], 0xcc);
            }
        }
    }
    Mem_Free(expected);
    Mem_Free(output);
    Video_Shutdown();
}

TEST(rectangle_overlap_and_cross_page_copy)
{
    Video_Init(&g_HeapAllocator);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        Video_WritePixel(i, 0, M_Index(i));
    }
    const uint8_t *const original = g_Video->pages[0];
    uint8_t saved[4][7];
    for (size_t y = 0; y < 4; y++) {
        memcpy(saved[y], original + (y + 3) * VIDEO_WIDTH + 5, 7);
    }
    Video_CopyRect(0, 5, 3, 7, 4, 6, 4);
    for (size_t y = 0; y < 4; y++) {
        CHECK(memcmp(original + (y + 4) * VIDEO_WIDTH + 6, saved[y], 7) == 0);
    }
    Video_CopyRect(0, 6, 4, 7, 4, 5, 3);
    for (size_t y = 0; y < 4; y++) {
        CHECK(memcmp(original + (y + 3) * VIDEO_WIDTH + 5, saved[y], 7) == 0);
    }
    Video_AccessPage(1);
    Video_CopyRect(0, 5, 3, 7, 4, 630, 396);
    for (size_t y = 0; y < 4; y++) {
        CHECK(
            memcmp(
                g_Video->pages[1] + (396 + y) * VIDEO_WIDTH + 630, saved[y], 7)
            == 0);
    }
    Video_Shutdown();
}

// Fills the drawing page with value, including the hidden tail.
static void M_Fill(const uint8_t value)
{
    for (uint32_t index = 0; index < VIDEO_PAGE_SIZE; index++) {
        Video_WritePixel(index, 0, value);
    }
}

TEST(snapshot_restores_whole_words_of_the_drawing_page)
{
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    for (uint32_t index = 0; index < VIDEO_PAGE_SIZE; index++) {
        Video_WritePixel(index, 0, M_Index(index));
    }
    Video_Snap();
    M_Fill(0);
    Video_AccessPage(0);
    M_Fill(15);
    Video_RestoreRect16(8, 88, 130, 18);
    Video_RestoreRect16(-8, 10, 32, 2);
    const uint8_t *const page = g_Video->pages[0];
    for (int32_t y = 0; y < 120; y++) {
        for (int32_t x = 0; x < VIDEO_WIDTH; x++) {
            const size_t index = (size_t)(y * VIDEO_WIDTH + x);
            // 8 + 130 needs nine words from 0; -8 + 32 three from the word
            // before the row, the last of the row above.
            const bool name = y >= 88 && y < 106 && x < 144;
            const bool left = (y == 10 || y == 11) && x < 32;
            const bool wrap = (y == 9 || y == 10) && x >= 624;
            const bool restored = name || left || wrap;
            CHECK_EQ_INT(page[index], restored ? M_Index(index) : 15);
        }
    }
    CHECK_EQ_INT(g_Video->pages[1][0], 0);
    Video_Shutdown();
}

TEST(snapshot_skips_words_past_the_plane_and_zeroes_the_tail)
{
    Video_Init(&g_HeapAllocator);
    M_Fill(7);
    Video_Snap();
    M_Fill(15);
    Video_RestoreRect16(0, -1, 16, 1);
    Video_RestoreRect16(0, 400, 16, 2);
    const uint8_t *const page = g_Video->pages[0];
    for (uint32_t x = 0; x < 16; x++) {
        CHECK_EQ_INT(page[399 * VIDEO_WIDTH + x], 15);
        CHECK_EQ_INT(page[VIDEO_VISIBLE_SIZE + x], 0);
        CHECK_EQ_INT(page[VIDEO_VISIBLE_SIZE + VIDEO_WIDTH + x], 0);
    }
    CHECK_EQ_INT(page[VIDEO_VISIBLE_SIZE + 16], 15);
    CHECK_EQ_INT(page[0], 15);
    Video_Shutdown();
}

TEST(dac_expands_four_bit_channels)
{
    static const uint8_t expected[16] = {
        0, 17, 34, 51, 68, 85, 102, 119, 136, 153, 170, 187, 204, 221, 238, 255,
    };
    Video_Init(&g_HeapAllocator);
    for (uint8_t i = 0; i < 16; i++) {
        Video_SetDac(i, i | 0x80, i, 15 - i);
        CHECK_EQ_INT(g_Video->palette[i].red, expected[i]);
        CHECK_EQ_INT(g_Video->palette[i].green, expected[i]);
        CHECK_EQ_INT(g_Video->palette[i].blue, expected[15 - i]);
        CHECK_EQ_INT(g_Video->palette[i].alpha, 255);
    }
    Video_Shutdown();
}
