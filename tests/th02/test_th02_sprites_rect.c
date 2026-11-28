#include "tests/test.h"
#include "th02/display/draw.h"
#include "th02/display/video.h"

#include "core/base/arena.h"
#include "core/base/memory.h"

#include <string.h>

static void M_Init(ARENA *const arena, PATTERN_BANK *const bank)
{
    Arena_Init(arena, "clipped sprite test", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    PatternBank_Init(bank, &g_HeapAllocator);
}

// Deleted: unaligned_narrow_bounds_include_the_right_and_bottom_pixels and
// clipped_color_planes_keep_clear_and_or_semantics_and_video_state pinned
// Draw_SpriteRect's clipping against arbitrary CLIP rectangles ({5,7,13,8},
// {639,399,639,399}, {1,0,2,0}) that no public call ever installs on
// g_Clip (only Draw_ClipReset or one of the four Draw_ClipSet* presets
// do); no reachable sequence reproduces them.

TEST(screen_edges_crop_shifted_pixels_without_touching_hidden_vram)
{
    ARENA arena;
    PATTERN_BANK bank;
    M_Init(&arena, &bank);
    uint8_t pixels[48];
    for (size_t i = 0; i < sizeof(pixels); i++) {
        pixels[i] = (i * 7) & 15;
    }
    CHECK(Result_Ignore(PatternBank_Put(&bank, 0, 16, 3, pixels, 0)));

    Draw_ClipReset();
    const int16_t lefts[] = { -17, -16, -15, -8,  -1,  0,  1,
                              7,   8,   15,  630, 639, 640 };
    const int16_t tops[] = { -3, -1, 0, 398, 399, 400 };
    for (size_t xi = 0; xi < sizeof(lefts) / sizeof(lefts[0]); xi++) {
        for (size_t yi = 0; yi < sizeof(tops) / sizeof(tops[0]); yi++) {
            memset(g_Video.pages[0], 9, VIDEO_PAGE_SIZE);
            Draw_SpriteRect(&bank.entries[0], lefts[xi], tops[yi]);
            for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
                uint8_t expected = 9;
                const int32_t x = (int32_t)(pixel % VIDEO_WIDTH) - lefts[xi];
                const int32_t y = (int32_t)(pixel / VIDEO_WIDTH) - tops[yi];
                if (pixel < VIDEO_VISIBLE_SIZE && x >= 0 && x < 16 && y >= 0
                    && y < 3 && pixels[y * 16 + x] != 0) {
                    expected = pixels[y * 16 + x];
                }
                CHECK_EQ_INT(g_Video.pages[0][pixel], expected);
            }
        }
    }
    PatternBank_Reset(&bank);
    Arena_Free(&arena);
}

TEST(signed_coordinate_overflow_preserves_the_unclipped_shortcut)
{
    ARENA arena;
    PATTERN_BANK bank;
    M_Init(&arena, &bank);
    uint8_t pixels[48];
    memset(pixels, 7, sizeof(pixels));
    CHECK(Result_Ignore(PatternBank_Put(&bank, 0, 16, 3, pixels, 0)));

    Draw_ClipReset();
    uint8_t *const expected = Mem_Alloc(VIDEO_PAGE_SIZE);
    const int16_t positions[][2] = { { INT16_MAX, 0 }, { 0, INT16_MAX } };
    for (size_t i = 0; i < 2; i++) {
        memset(g_Video.pages[0], 9, VIDEO_PAGE_SIZE);
        Draw_Sprite(&bank.entries[0], positions[i][0], positions[i][1]);
        memcpy(expected, g_Video.pages[0], VIDEO_PAGE_SIZE);
        memset(g_Video.pages[0], 9, VIDEO_PAGE_SIZE);
        Draw_SpriteRect(&bank.entries[0], positions[i][0], positions[i][1]);
        CHECK(memcmp(g_Video.pages[0], expected, VIDEO_PAGE_SIZE) == 0);
    }
    Mem_Free(expected);
    PatternBank_Reset(&bank);
    Arena_Free(&arena);
}
