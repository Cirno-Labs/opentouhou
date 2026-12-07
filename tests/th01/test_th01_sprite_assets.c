#include "tests/test.h"
#include "tests/th01/th01_sprites.h"
#include "th01/assets/loaders/sprite_assets.h"

#include "core/base/memory.h"

#include <string.h>

TEST(missing_sheets_leave_assets_empty)
{
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    PELLET_ASSETS *assets = nullptr;
    CHECK(!Result_Ignore(SpriteAssets_LoadPellets(vfs, nullptr, &assets)));
    CHECK(assets == nullptr);
    Vfs_Destroy(vfs);
}

TEST(pellets_load_pre_shifted_big_endian_rows)
{
    VFS *const vfs = Th01Test_Sprites();
    PELLET_ASSETS *assets = nullptr;
    CHECK(IS_OK(SpriteAssets_LoadPellets(vfs, &g_HeapAllocator, &assets)));
    CHECK(
        memcmp(assets->pellets[0][0][0], (uint8_t[2]) { 0x3c, 0x00 }, 2) == 0);
    CHECK(
        memcmp(assets->pellets[0][7][2], (uint8_t[2]) { 0x01, 0xfe }, 2) == 0);
    CHECK(
        memcmp(assets->pellets[2][3][1], (uint8_t[2]) { 0x04, 0x80 }, 2) == 0);
    CHECK(memcmp(assets->pellets[2][0][0], (uint8_t[2]) {}, 2) == 0);
    CHECK(memcmp(assets->clouds[0][0], (uint8_t[2]) { 0x07, 0xe0 }, 2) == 0);
    CHECK(memcmp(assets->clouds[1][0], (uint8_t[2]) { 0x01, 0x80 }, 2) == 0);
    Mem_Free(assets);
    Vfs_Destroy(vfs);
}
