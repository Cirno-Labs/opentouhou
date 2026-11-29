#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/opening.h"

#include "core/base/arena.h"
#include "core/text/font_registry.h"

#include <string.h>

typedef struct {
    uint8_t bytes[64];
    size_t bits;
} PICTURE;

static void M_Bits(PICTURE *const picture, const char *text)
{
    while (*text != '\0') {
        if (*text++ == '1') {
            picture->bytes[18 + picture->bits / 8] |=
                0x80u >> (picture->bits % 8);
        }
        picture->bits++;
    }
}

static PICTURE M_Picture(const uint16_t width)
{
    PICTURE picture = { .bytes = { 'P', 'i', 0x1a, 0, 0x80, 1, 2, 4, 'P', 'C',
                                   '9', '8' } };
    picture.bytes[14] = width >> 8;
    picture.bytes[15] = (uint8_t)width;
    picture.bytes[16] = 400 >> 8;
    picture.bytes[17] = 400 & 255;
    M_Bits(&picture, "01111100100");
    const uint32_t pairs = (uint32_t)width * 400 / 2;
    int32_t exponent = 0;
    for (uint32_t rest = pairs; rest > 1; rest >>= 1) {
        M_Bits(&picture, "1");
        exponent++;
    }
    M_Bits(&picture, "0");
    for (int32_t bit = exponent - 1; bit >= 0; bit--) {
        M_Bits(&picture, (pairs & (1u << bit)) != 0 ? "1" : "0");
    }
    return picture;
}

static void M_Save(
    const char *const directory, const char *const name,
    const void *const bytes, const size_t size)
{
    char *const path = TestDir_Join(directory, name);
    TestDir_Write(path, bytes, size);
    Mem_Free(path);
}

static void M_Files(
    const char *const directory, const uint16_t width,
    const uint8_t window_count, const bool include_font)
{
    const PICTURE picture = M_Picture(width);
    M_Save(directory, "TL01.PI", picture.bytes, 18 + (picture.bits + 7) / 8);
    M_Save(directory, "TL02.PI", picture.bytes, 18 + (picture.bits + 7) / 8);
    const size_t window_size = 32 + (size_t)window_count * 16 * 128 / 2;
    uint8_t *const window = Mem_AllocZ(window_size);
    memcpy(window, "BFNT\x1a", 5);
    window[5] = 3;
    window[8] = 16;
    window[10] = 128;
    window[14] = window_count - 1;
    window[32] = 0x12;
    M_Save(directory, "OPWIN.BFT", window, window_size);
    Mem_Free(window);
    if (include_font) {
        uint8_t *const font = Mem_AllocZ(8224);
        memcpy(font, "BFNT\x1a", 5);
        font[8] = font[10] = 16;
        font[14] = 255;
        font[32] = 0x81;
        font[32 + 255 * 32 + 1] = 1;
        M_Save(directory, "MIKOFT.BFT", font, 8224);
        Mem_Free(font);
    }
}

static void M_Font(TEXT_FONT *const font)
{
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    rom[0x800 + ' ' * 16] = 0x80;
    FontRegistry_AddFile("FONT.ROM", "generated opening assets", rom, 288768);
    Mem_Free(rom);
    CHECK(Result_Ignore(Fonts_Open(font)));
}

TEST(loads_generated_opening_assets_and_keeps_pixels_after_the_files_close)
{
    char *const directory = TestDir_Prepare("complete");
    M_Files(directory, 640, 3, true);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    TEXT_FONT font;
    M_Font(&font);
    ARENA arena;
    Arena_Init(&arena, "opening asset test", 2 * 1024 * 1024);
    OPENING_ASSETS assets;
    CHECK(Result_Ignore(
        Opening_LoadAssets(files, &font, Arena_Allocator(&arena), &assets)));
    Vfs_Destroy(files);
    CHECK_EQ_INT(assets.title.width, 640);
    CHECK_EQ_INT(assets.background.height, 400);
    CHECK(assets.title.pixels != assets.background.pixels);
    CHECK_EQ_INT(assets.title.pixels[0], 1);
    CHECK_EQ_INT(assets.title.pixels[1], 14);
    CHECK_EQ_INT(assets.title.pixels[640 * 400 - 1], 14);
    CHECK_EQ_INT(assets.window.count, 3);
    CHECK_EQ_INT(assets.window.pixels[0], 1);
    CHECK_EQ_INT(assets.window.pixels[1], 2);
    CHECK_EQ_INT(assets.gaiji[0].rows[0], 0x8100);
    CHECK_EQ_INT(assets.gaiji[255].rows[0], 1);
    CHECK_EQ_INT(assets.space.rows[0], 0x8000);
    CHECK_EQ_INT(assets.space.advance, 8);
    Fonts_Close(&font);
    FontRegistry_Reset(false);
    Arena_Free(&arena);
    Mem_Free(directory);
}

TEST(rejects_incompatible_scene_geometry_and_missing_font_with_group_cleanup)
{
    TEXT_FONT font;
    M_Font(&font);
    for (size_t invalid = 0; invalid < 3; invalid++) {
        char *const directory = TestDir_Prepare("invalid");
        M_Files(
            directory, invalid == 0 ? 320 : 640, invalid == 1 ? 2 : 3,
            invalid != 2);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
        ARENA arena;
        Arena_Init(&arena, "invalid opening assets", 2 * 1024 * 1024);
        OPENING_ASSETS assets;
        CHECK(!Result_Ignore(Opening_LoadAssets(
            files, &font, Arena_Allocator(&arena), &assets)));
        CHECK_EQ_INT(assets.space.advance, 0);
        CHECK_EQ_INT(assets.gaiji[0].advance, 0);
        Vfs_Destroy(files);
        Arena_Free(&arena);
        Mem_Free(directory);
    }
    Fonts_Close(&font);
    FontRegistry_Reset(false);
}
