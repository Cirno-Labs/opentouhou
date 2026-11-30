#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/opening.h"
#include "th03/assets/stage_intro.h"

#include "core/base/arena.h"
#include "core/text/font_registry.h"

#include <stdio.h>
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

static PICTURE M_Picture(const uint16_t width, const uint16_t height)
{
    PICTURE picture = { .bytes = { 'P', 'i', 0x1a, 0, 0x80, 1, 2, 4, 'P', 'C',
                                   '9', '8' } };
    picture.bytes[14] = width >> 8;
    picture.bytes[15] = (uint8_t)width;
    picture.bytes[16] = height >> 8;
    picture.bytes[17] = height & 255;
    M_Bits(&picture, "01111100100");
    const uint32_t pairs = (uint32_t)width * height / 2;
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
    const PICTURE picture = M_Picture(width, 400);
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

static void M_StageFiles(const char *const directory, const uint8_t invalid)
{
    for (size_t i = 0; i < 48; i++) {
        char path[20];
        uint16_t width = 640;
        uint16_t height;
        if (i < 6) {
            snprintf(path, sizeof(path), "STNX%u.PI", (unsigned)i);
            height = i == 0 ? 400 : 96;
        } else if (i == 6) {
            snprintf(path, sizeof(path), "EN2.PI");
            width = invalid == 1 ? 320 : 640;
            height = 48;
        } else if (i < 12) {
            snprintf(path, sizeof(path), "ENEMY%02u.PI", (unsigned)i - 7);
            height = 192;
        } else {
            const unsigned id = (unsigned)(i - 12) / 2;
            snprintf(
                path, sizeof(path), "%02u%s.PI", id,
                (i & 1) != 0 ? "EX" : "16");
            width = 320;
            height = (i & 1) == 0                  ? 16
                : id < 2 || (id >= 10 && id <= 13) ? 144
                                                   : 128;
            if (i == 47 && invalid == 2) {
                continue;
            }
        }
        const PICTURE picture = M_Picture(width, height);
        M_Save(directory, path, picture.bytes, 18 + (picture.bits + 7) / 8);
    }
    const size_t count = invalid == 3 ? 9 : 10;
    const size_t plane = 32 / 8 * 34;
    const size_t size = 16 + plane * 5 * count;
    uint8_t *const numbers = Mem_AllocZ(size);
    numbers[0] = (uint8_t)plane;
    numbers[1] = plane >> 8;
    numbers[2] = 32;
    numbers[4] = 34;
    numbers[10] = (uint8_t)count;
    M_Save(directory, "ST.CD2", numbers, size);
    Mem_Free(numbers);
}

TEST(loads_generated_stage_pictures_and_padded_unicode_before_simulation)
{
    char *const directory = TestDir_Prepare("stage");
    M_StageFiles(directory, 0);
    TEXT_FONT font;
    M_Font(&font);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    ARENA arena;
    Arena_Init(&arena, "stage intro assets", 8 * 1024 * 1024);
    STAGE_INTRO_ASSETS assets;
    CHECK(Result_Ignore(
        StageIntro_LoadAssets(files, &font, Arena_Allocator(&arena), &assets)));
    Vfs_Destroy(files);
    Fonts_Close(&font);
    FontRegistry_Reset(false);
    CHECK_EQ_INT(assets.backgrounds[0].pixels[0], 1);
    CHECK_EQ_INT(assets.backgrounds[0].pixels[1], 14);
    CHECK_EQ_INT(assets.backgrounds[5].height, 96);
    CHECK_EQ_INT(assets.shots[0][1].height, 144);
    CHECK_EQ_INT(assets.shots[17][1].height, 128);
    CHECK_EQ_INT(assets.numbers.count, 10);
    for (size_t i = 0; i < 9; i++) {
        size_t width = 0;
        for (int32_t j = 0; j < assets.titles[i].count; j++) {
            width += assets.titles[i].glyphs[j].advance;
        }
        CHECK_EQ_INT(width, 224);
    }
    CHECK_EQ_INT(assets.names[0].count, 8);
    CHECK_EQ_INT(assets.names[3].glyphs[0].advance, 16);
    Arena_Free(&arena);
    Mem_Free(directory);
}

TEST(rejects_incompatible_stage_picture_number_bank_and_missing_picture)
{
    TEXT_FONT font;
    M_Font(&font);
    for (uint8_t invalid = 1; invalid <= 3; invalid++) {
        char *const directory = TestDir_Prepare("invalid-stage");
        M_StageFiles(directory, invalid);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
        ARENA arena;
        Arena_Init(&arena, "invalid stage assets", 8 * 1024 * 1024);
        STAGE_INTRO_ASSETS assets;
        CHECK(!Result_Ignore(StageIntro_LoadAssets(
            files, &font, Arena_Allocator(&arena), &assets)));
        CHECK_EQ_INT(assets.titles[0].count, 0);
        Vfs_Destroy(files);
        Arena_Free(&arena);
        Mem_Free(directory);
    }
    Fonts_Close(&font);
    FontRegistry_Reset(false);
}
