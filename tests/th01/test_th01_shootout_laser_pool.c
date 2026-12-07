#include "tests/test.h"
#include "tests/th01/th01_sprites.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_world.h"
#include "th01/shootout_laser_pool.h"

#include "core/base/memory.h"

#include <string.h>

TEST(asset_errors_do_not_publish)
{
    Th01Test_ResetWorld();
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    SHOOTOUT_LASERS_ASSETS *assets = nullptr;
    CHECK(!Result_Ignore(ShootoutLaserPool_LoadAssets(vfs, nullptr, &assets)));
    CHECK(assets == nullptr);
    Vfs_Destroy(vfs);
}

TEST(loads_each_width_as_a_cel_of_eight_shifts)
{
    VFS *const vfs = Th01Test_Sprites();
    SHOOTOUT_LASERS_ASSETS *assets = nullptr;
    CHECK(IS_OK(ShootoutLaserPool_LoadAssets(vfs, &g_HeapAllocator, &assets)));
    CHECK(memcmp(assets->masks[0][0], (uint8_t[2]) { 0x80, 0x00 }, 2) == 0);
    CHECK(memcmp(assets->masks[0][7], (uint8_t[2]) { 0x01, 0x00 }, 2) == 0);
    CHECK(memcmp(assets->masks[7][0], (uint8_t[2]) { 0xff, 0x00 }, 2) == 0);
    CHECK(memcmp(assets->masks[7][7], (uint8_t[2]) { 0x01, 0xfe }, 2) == 0);
    Mem_Free(assets);
    Vfs_Destroy(vfs);
}

TEST(final_cached_group_omits_drawing_and_hit)
{
    Th01Test_ResetWorld();
    Video_Init(&g_HeapAllocator);
    SHOOTOUT_LASERS_ASSETS assets;
    memset(&assets, 0xff, sizeof(assets));
    Player_MoveTo(300);
    ShootoutLaserPool_Spawn(0, 304, 377, 640, 377, 64, 7, 10, 1);
    ShootoutLaserPool_Update(0, &assets);
    CHECK(!g_Player->is_hit);
    CHECK_EQ_INT(Th01Test_Pixel(0, 304, 377), 0);
    ShootoutLaserPool_Update(0, &assets);
    CHECK(g_Player->is_hit);
    CHECK_EQ_INT(Th01Test_Pixel(0, 304, 377), 7);
    CHECK_EQ_INT(Th01Test_Pixel(0, 319, 377), 7);
    CHECK_EQ_INT(Th01Test_Pixel(0, 320, 377), 0);
    Mem_Free(g_Video->pages[0]);
}

TEST(hit_uses_cached_left_and_y_even_with_empty_masks)
{
    Th01Test_ResetWorld();
    Video_Init(&g_HeapAllocator);
    SHOOTOUT_LASERS_ASSETS assets = {};
    const int16_t xs[] = { 303, 304, 323, 324 };
    const int16_t ys[] = { 376, 377, 400 };
    for (int32_t x = 0; x < 4; x++) {
        for (int32_t y = 0; y < 3; y++) {
            for (int32_t mode = 0; mode < 2; mode++) {
                Player_Init();
                Player_MoveTo(300);
                if (mode == 1) {
                    Player_BecomeInvincible();
                }
                ShootoutLaserPool_Init();
                ShootoutLaserPool_Spawn(
                    0, xs[x], ys[y], xs[x], ys[y] + 10, 16, 7, 10, 1);
                ShootoutLaserPool_Update(0, &assets);
                CHECK(
                    g_Player->is_hit == (x > 0 && x < 3 && y > 0 && mode == 0));
            }
        }
    }
    Mem_Free(g_Video->pages[0]);
}

TEST(mask_bytes_and_shifts_use_loaded_order_and_current_page)
{
    Th01Test_ResetWorld();
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    SHOOTOUT_LASERS_ASSETS assets = {};
    assets.masks[7][3][0] = 0x10;
    assets.masks[7][3][1] = 0x40;
    ShootoutLaserPool_Spawn(0, 99, 100, 99, 200, 16, 5, 10, 8);
    ShootoutLaserPool_Update(0, &assets);
    CHECK_EQ_INT(Th01Test_Pixel(1, 99, 100), 5);
    CHECK_EQ_INT(Th01Test_Pixel(1, 105, 100), 5);
    CHECK_EQ_INT(Th01Test_Pixel(1, 99, 101), 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 99, 100), 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    Mem_Free(g_Video->pages[0]);
}

TEST(pool_order_preserves_page_change)
{
    Th01Test_ResetWorld();
    Video_Init(&g_HeapAllocator);
    Video_AccessPage(1);
    SHOOTOUT_LASERS_ASSETS assets;
    memset(&assets, 0xff, sizeof(assets));
    ShootoutLaserPool_Spawn(0, 100, 100, 100, 200, 8, 7, 0, 1);
    ShootoutLaserPool_Spawn(9, 200, 100, 200, 200, 16, 5, 10, 1);
    ShootoutLaserPool_UpdateAll(&assets);
    CHECK_EQ_INT(Th01Test_Pixel(0, 200, 100), 5);
    CHECK_EQ_INT(Th01Test_Pixel(1, 200, 100), 0);
    Mem_Free(g_Video->pages[0]);
}

TEST(reset_passes_raw_low_words)
{
    Th01Test_ResetWorld();
    uint8_t *const expected = Mem_Alloc(VIDEO_PAGE_SIZE);
    Video_Init(&g_HeapAllocator);
    memset(g_Video->pages[1], 7, VIDEO_PAGE_SIZE);
    Video_LineErase(256, 256, 256, 256);
    memcpy(expected, g_Video->pages[0], VIDEO_PAGE_SIZE);
    Mem_Free(g_Video->pages[0]);
    Video_Init(&g_HeapAllocator);
    memset(g_Video->pages[1], 7, VIDEO_PAGE_SIZE);
    ShootoutLaserPool_Spawn(0, 1, 1, 1, 2, 8, 7, 20, 1);
    ShootoutLaserPool_Spawn(1, 10, 100, 10, 400, 8, 7, 20, 1);
    ShootoutLaserPool_EraseAndReset(1);
    CHECK(memcmp(g_Video->pages[0], expected, VIDEO_PAGE_SIZE) == 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 248, 255), 7);
    CHECK_EQ_INT(Th01Test_Pixel(0, 0, 0), 0);
    Mem_Free(g_Video->pages[0]);
    Mem_Free(expected);
}
