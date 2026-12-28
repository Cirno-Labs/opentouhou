#include "tests/test.h"
#include "tests/th01/th01_sprites.h"
#include "tests/th01/th01_video.h"
#include "th01/transition.h"

#include "core/base/arena.h"
#include "core/base/memory.h"

#include <string.h>

// Masks that let the first diagonal copy whole cells and the second only
// each cell's first column, so that the first one's tips count the frames.
static void M_CountingMasks(TRANSITION_ASSETS *const assets)
{
    memset(assets, 0, sizeof(*assets));
    memset(assets->masks[2], 0x7f, sizeof(assets->masks[2]));
}

// Counts the frames drawn so far: the first diagonal's tip walks the top
// row, then down the right column, copying page 1 (filled with color).
static int32_t M_Frames(const uint8_t color)
{
    int32_t frames = 0;
    for (int32_t x = 0; x < VIDEO_WIDTH; x += 8) {
        frames += Th01Test_Pixel(0, x + 1, 0) == color;
    }
    for (int32_t y = 8; y < VIDEO_HEIGHT; y += 8) {
        frames += Th01Test_Pixel(0, VIDEO_WIDTH - 7, y) == color;
    }
    return frames;
}

TEST(missing_sheet_leaves_assets_empty)
{
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    TRANSITION_ASSETS *assets = nullptr;
    CHECK(!Result_Ignore(Transition_LoadAssets(vfs, nullptr, &assets)));
    CHECK(assets == nullptr);
    Vfs_Destroy(vfs);
}

TEST(loads_the_masks_from_the_built_in_sheet)
{
    ARENA arena;
    Arena_Create(&arena, "transition", 1024 * 1024);
    VFS *const vfs = Th01Test_Sprites();
    TRANSITION_ASSETS *assets = nullptr;
    CHECK(IS_OK(Transition_LoadAssets(vfs, Arena_Allocator(&arena), &assets)));
    const uint8_t second[8] = {
        0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa,
    };
    const uint8_t fourth[8] = {
        0x00, 0xdd, 0x00, 0x77, 0x00, 0xdd, 0x00, 0x77,
    };
    CHECK(memcmp(assets->masks[0], (uint8_t[8]) {}, 8) == 0);
    CHECK(memcmp(assets->masks[1], second, 8) == 0);
    CHECK(memcmp(assets->masks[3], fourth, 8) == 0);
    CHECK(memcmp(assets->masks[9], (uint8_t[8]) {}, 8) == 0);
    Vfs_Destroy(vfs);
    Arena_Free(&arena);
}

TEST(zero_delay_finishes_and_supports_saved_palette_alias)
{
    ARENA arena;
    Arena_Create(&arena, "transition", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    memset(g_Video->pages[0], 9, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 6, VIDEO_PAGE_SIZE);
    TRANSITION_ASSETS assets = {};
    Colors_Init();
    Colors_SetGray(3);
    Transition_Init();
    CHECK(Transition_BeginDiagonal(&g_Colors->saved, &assets, 0, 123));
    CHECK(memcmp(g_Video->pages[0], g_Video->pages[1], VIDEO_PAGE_SIZE) == 0);
    CHECK_EQ_INT(g_Colors->saved.colors[0][0], 3);
    CHECK_EQ_INT(g_Video->palette[0].red, 51);
    CHECK(Transition_Advance(&g_Colors->saved, &assets, 123));
    Arena_Free(&arena);
}

TEST(fractional_delays_include_the_final_empty_frame)
{
    ARENA arena;
    Arena_Create(&arena, "transition", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    memset(g_Video->pages[1], 7, VIDEO_PAGE_SIZE);
    TRANSITION_ASSETS assets;
    M_CountingMasks(&assets);
    Colors_Init();
    Colors_Set(&(const COLORS) {});
    COLORS target = {};
    target.colors[0][0] = 15;
    Transition_Init();
    CHECK(!Transition_BeginDiagonal(&target, &assets, 40, 100));
    CHECK_EQ_INT(M_Frames(7), 1);
    CHECK_EQ_INT(g_Colors->saved.colors[0][0], 1);
    uint8_t *const frozen = Arena_Alloc(&arena, VIDEO_PAGE_SIZE * 2);
    memcpy(frozen, g_Video->pages[0], VIDEO_PAGE_SIZE * 2);
    CHECK(!Transition_Advance(&target, &assets, 100));
    CHECK(memcmp(frozen, g_Video->pages[0], VIDEO_PAGE_SIZE * 2) == 0);
    CHECK(!Transition_Advance(&target, &assets, 102));
    CHECK_EQ_INT(M_Frames(7), 1);
    CHECK(!Transition_Advance(&target, &assets, 103));
    CHECK_EQ_INT(M_Frames(7), 2);
    CHECK(!Transition_Advance(&target, &assets, 105));
    CHECK_EQ_INT(M_Frames(7), 3);
    CHECK(!Transition_Advance(&target, &assets, 408));
    CHECK_EQ_INT(M_Frames(7), 129);
    CHECK(!Transition_Advance(&target, &assets, 410));
    CHECK(!Transition_Advance(&target, &assets, 411));
    CHECK(Transition_Advance(&target, &assets, 412));
    CHECK(Transition_Advance(&target, &assets, 413));
    CHECK_EQ_INT(g_Colors->saved.colors[0][0], 15);
    Arena_Free(&arena);
}

TEST(live_target_mutation_and_large_tick_gap)
{
    ARENA arena;
    Arena_Create(&arena, "transition", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    TRANSITION_ASSETS assets = {};
    Colors_Init();
    Colors_Set(&(const COLORS) {});
    COLORS target = {};
    target.colors[2][1] = 15;
    Transition_Init();
    CHECK(!Transition_BeginDiagonal(&target, &assets, 65535, 0));
    CHECK_EQ_INT(g_Colors->saved.colors[2][1], 1);
    target.colors[2][1] = 0;
    CHECK(Transition_Advance(&target, &assets, UINT64_MAX));
    CHECK_EQ_INT(g_Colors->saved.colors[2][1], 0);
    CHECK_EQ_INT(g_Colors->saved.colors[2][1], 0);
    Arena_Free(&arena);
}

TEST(sub_tick_delays_catch_up_without_rounding_each_step)
{
    ARENA arena;
    Arena_Create(&arena, "transition", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    memset(g_Video->pages[1], 7, VIDEO_PAGE_SIZE);
    TRANSITION_ASSETS assets;
    M_CountingMasks(&assets);
    Colors_Init();
    Transition_Init();
    CHECK(!Transition_BeginDiagonal(&g_Colors->saved, &assets, 1, 0));
    CHECK(!Transition_Advance(&g_Colors->saved, &assets, 1));
    CHECK_EQ_INT(M_Frames(7), 17);
    CHECK(!Transition_Advance(&g_Colors->saved, &assets, 7));
    CHECK_EQ_INT(M_Frames(7), 117);
    CHECK(Transition_Advance(&g_Colors->saved, &assets, 8));
    Arena_Free(&arena);
}
