#include "tests/test.h"
#include "th03/display/video.h"

#include "core/base/arena.h"

#include <string.h>

static GFX_COLOR m_Palette[16];

TEST(page_selectors_and_masks_preserve_independent_indexed_storage)
{
    ARENA arena;
    Arena_Create(&arena, "TH03 video test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    CHECK(g_Video->pages[0] != g_Video->pages[1]);
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    for (size_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video->palette[i].alpha, 255);
    }
    Video_ShowPage(3);
    Video_AccessPage(2);
    Video_WritePixel(0, 0, 15);
    Video_WritePixel(0, 5, 2);
    CHECK_EQ_INT(g_Video->pages[0][0], 7);
    CHECK_EQ_INT(g_Video->pages[1][0], 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    Video_AccessPage(255);
    Video_WritePixel(VIDEO_PAGE_SIZE - 1, 0, 12);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 1], 12);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_PAGE_SIZE - 1], 0);
    Video_FillPixels(VIDEO_PAGE_SIZE - 3, 2, 0x1d);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 4], 0);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 3], 13);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 2], 13);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 1], 12);
    Arena_Free(&arena);
}

TEST(clear_and_copy_preserve_storage_outside_the_selected_mode)
{
    for (int mode = VIDEO_400_LINES; mode <= VIDEO_200_LINES; mode++) {
        ARENA arena;
        Arena_Create(&arena, "TH03 video test", 1024 * 1024);
        Video_Init(Arena_Allocator(&arena));
        const size_t size = mode == VIDEO_200_LINES //
            ? VIDEO_VISIBLE_SIZE / 2
            : VIDEO_VISIBLE_SIZE;
        Video_WritePixel(0, 0, 3);
        Video_WritePixel(size - 1, 0, 4);
        Video_WritePixel(size, 0, 5);
        Video_AccessPage(1);
        Video_WritePixel(size, 0, 9);
        Video_WritePixel(VIDEO_PAGE_SIZE - 1, 0, 12);
        Video_ShowPage(0);
        Video_SetMode(mode);
        Video_CopyPage(3);
        CHECK_EQ_INT(g_Video->drawing_page, 1);
        CHECK_EQ_INT(g_Video->visible_page, 0);
        CHECK_EQ_INT(g_Video->pages[1][0], 3);
        CHECK_EQ_INT(g_Video->pages[1][size - 1], 4);
        CHECK_EQ_INT(g_Video->pages[1][size], 9);
        CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 1], 12);
        Video_Clear();
        CHECK_EQ_INT(g_Video->pages[1][0], 0);
        CHECK_EQ_INT(g_Video->pages[1][size - 1], 0);
        CHECK_EQ_INT(g_Video->pages[1][size], 9);
        CHECK_EQ_INT(g_Video->pages[1][VIDEO_PAGE_SIZE - 1], 12);
        CHECK_EQ_INT(g_Video->pages[0][0], 3);
        CHECK_EQ_INT(g_Video->pages[0][size], 5);
        Arena_Free(&arena);
    }
}

TEST(scanout_doubles_battle_rows_and_preserves_menu_rows_and_padding)
{
    ARENA arena;
    Arena_Create(&arena, "TH03 video test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Video_AccessPage(1);
    for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
        Video_WritePixel(y * VIDEO_WIDTH, 0, y % 16);
        Video_WritePixel(y * VIDEO_WIDTH + 639, 0, (y + 7) % 16);
    }
    uint8_t *const pixels = Arena_Alloc(&arena, 648 * VIDEO_HEIGHT);
    memset(pixels, 0xff, 648 * VIDEO_HEIGHT);
    Video_ShowPage(1);
    for (int mode = VIDEO_400_LINES; mode <= VIDEO_200_LINES; mode++) {
        Video_SetMode(mode);
        const VIDEO before = *g_Video;
        Video_Scanout(pixels, 648, m_Palette);
        for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
            const size_t row = mode == VIDEO_200_LINES ? y / 2 : y;
            CHECK_EQ_INT(pixels[y * 648], row % 16);
            CHECK_EQ_INT(pixels[y * 648 + 639], (row + 7) % 16);
            CHECK_EQ_INT(pixels[y * 648 + 640], 255);
        }
        CHECK(memcmp(&before, g_Video, sizeof(before)) == 0);
    }
    Arena_Free(&arena);
}

TEST(rectangles_restore_other_pages_and_copy_overlapping_rows)
{
    ARENA arena;
    Arena_Create(&arena, "TH03 rectangle test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    for (size_t y = 0; y < 6; y++) {
        Video_WritePixel(y * VIDEO_WIDTH + 16, 0, y + 1);
    }
    Video_CopyRect(0, 16, 0, 8, 6, 16, 2);
    for (size_t y = 0; y < 6; y++) {
        CHECK_EQ_INT(g_Video->pages[0][(y + 2) * VIDEO_WIDTH + 16], y + 1);
    }
    Video_AccessPage(1);
    Video_WritePixel(256 * VIDEO_WIDTH + 176, 0, 13);
    Video_AccessPage(0);
    Video_CopyRect(1, 176, 256, 16, 144, 176, 256);
    CHECK_EQ_INT(g_Video->pages[0][256 * VIDEO_WIDTH + 176], 13);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    Arena_Free(&arena);
}

TEST(scanout_scroll_wraps_without_moving_the_stored_pages)
{
    ARENA arena;
    Arena_Create(&arena, "TH03 scroll test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    Video_WritePixel(0, 0, 1);
    Video_WritePixel(396 * 640, 0, 2);
    uint8_t *const pixels = Arena_Alloc(&arena, VIDEO_VISIBLE_SIZE);
    Video_ScrollUp(396);
    Video_Scanout(pixels, VIDEO_WIDTH, m_Palette);
    CHECK_EQ_INT(pixels[0], 2);
    CHECK_EQ_INT(pixels[4 * 640], 1);
    CHECK_EQ_INT(g_Video->pages[0][0], 1);
    Video_ScrollUp(400);
    Video_Scanout(pixels, VIDEO_WIDTH, m_Palette);
    CHECK_EQ_INT(pixels[0], 1);
    Arena_Free(&arena);
}
