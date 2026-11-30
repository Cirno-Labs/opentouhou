#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/battle.h"

#include "core/base/arena.h"
#include "core/text/font_registry.h"

#include <stdio.h>
#include <string.h>

static void M_Font(TEXT_FONT *const font)
{
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "generated battle assets", rom, 288768);
    Mem_Free(rom);
    CHECK(Result_Ignore(Fonts_Open(font)));
}

static void M_Save(
    const char *const directory, const char *const name, const void *const data,
    const size_t size)
{
    char *const path = TestDir_Join(directory, name);
    TestDir_Write(path, data, size);
    Mem_Free(path);
}

static void M_Bank(
    const char *const directory, const char *const name, const uint16_t width,
    const uint16_t height, const uint16_t count, const uint8_t bits,
    const uint8_t value)
{
    const size_t size = 32 + (size_t)width * height * count * bits / 8;
    uint8_t *const bytes = Mem_AllocZ(size);
    memcpy(bytes, "BFNT\x1a", 5);
    bytes[5] = bits == 4 ? 3 : 0;
    bytes[8] = (uint8_t)width;
    bytes[9] = width >> 8;
    bytes[10] = (uint8_t)height;
    bytes[11] = height >> 8;
    bytes[14] = (uint8_t)(count - 1);
    bytes[15] = (count - 1) >> 8;
    bytes[32] = value;
    M_Save(directory, name, bytes, size);
    Mem_Free(bytes);
}

static void M_Files(const char *const directory, const uint8_t invalid)
{
    uint8_t *const portrait = Mem_AllocZ(33120);
    portrait[0] = portrait[6624] = 0x80;
    for (uint8_t i = 0; i < 18; i++) {
        char name[16];
        snprintf(name, sizeof(name), "%02uCH.BF2", i);
        M_Bank(
            directory, name, 32, 32, invalid == 1 && i == 17 ? 8 : 9, 4,
            (uint8_t)(i % 15 + 1));
        snprintf(name, sizeof(name), "%02uBM.MRS", i);
        M_Save(directory, name, portrait, 33120);
        snprintf(name, sizeof(name), "%02uEX.MRS", i);
        M_Save(
            directory, name, portrait, invalid == 2 && i == 17 ? 33119 : 33120);
    }
    Mem_Free(portrait);
    M_Bank(directory, "LOSE.BF2", 64, 32, 4, 4, 1);
    M_Bank(directory, "ROUND.BF2", 32, 16, 22, 4, 2);
    M_Bank(directory, "ZIKICW.BF2", 32, 16, invalid == 3 ? 15 : 16, 4, 3);
    M_Bank(directory, "GAMEFT.BFT", 16, 16, 256, 1, 0x80);
    const uint8_t scripts[] = { 10, 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0 };
    M_Save(
        directory, "ENEDAT.DAT", scripts, invalid == 4 ? 13 : sizeof(scripts));
}

TEST(
    loads_all_palette_selections_and_common_battle_resources_into_owned_storage)
{
    char *const directory = TestDir_Prepare("complete");
    M_Files(directory, 0);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    ARENA arena;
    Arena_Init(&arena, "battle assets", 16 * 1024 * 1024);
    TEXT_FONT font;
    M_Font(&font);
    BATTLE_ASSETS assets;
    CHECK(Result_Ignore(
        Battle_LoadAssets(files, &font, Arena_Allocator(&arena), &assets)));
    Vfs_Destroy(files);
    for (uint8_t i = 0; i < 18; i++) {
        CHECK_EQ_INT(assets.players[i].count, 9);
        CHECK_EQ_INT(assets.players[i].pixels[1], i % 15 + 1);
        SPRITE_PIXEL pixel;
        CHECK(
            Result_Ignore(Sprites_Pixel(&assets.bombs[i], 0, 0, 183, &pixel)));
        CHECK(pixel.active && pixel.clear);
        CHECK_EQ_INT(pixel.color, 1);
        CHECK(Result_Ignore(
            Sprites_Pixel(&assets.portraits[i], 0, 0, 183, &pixel)));
        CHECK(pixel.active && pixel.clear);
        CHECK_EQ_INT(pixel.color, 1);
    }
    CHECK_EQ_INT(assets.loss.width, 64);
    CHECK_EQ_INT(assets.round.count, 22);
    CHECK_EQ_INT(assets.rings.count, 16);
    CHECK_EQ_INT(assets.gaiji[0].rows[0], 0x8000);
    CHECK_EQ_INT(assets.formations.count, 2);
    CHECK_EQ_INT(assets.formations.items[1].scripts[0].size, 1);
    CHECK_EQ_INT(assets.formations.items[1].scripts[0].data[0], 0);
    Fonts_Close(&font);
    Arena_Free(&arena);
    Mem_Free(directory);
}

TEST(rejects_invalid_late_palette_banks_common_patterns_and_formation_extents)
{
    for (uint8_t invalid = 1; invalid <= 4; invalid++) {
        char name[16];
        snprintf(name, sizeof(name), "invalid%u", invalid);
        char *const directory = TestDir_Prepare(name);
        M_Files(directory, invalid);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
        ARENA arena;
        Arena_Init(&arena, "invalid battle assets", 16 * 1024 * 1024);
        TEXT_FONT font;
        M_Font(&font);
        BATTLE_ASSETS assets;
        CHECK(!Result_Ignore(
            Battle_LoadAssets(files, &font, Arena_Allocator(&arena), &assets)));
        Vfs_Destroy(files);
        Fonts_Close(&font);
        Arena_Free(&arena);
        Mem_Free(directory);
    }
}
