#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th03/fakes/font_assets.h"
#include "th03/assets/loaders/winner.h"

#include "core/base/arena.h"

#include <stdio.h>
#include <string.h>

// Checks the lines the load passed to the fonts: 61 bytes each, without
// line breaks.
static void M_CheckLines(void)
{
    for (size_t i = 0; i < fake_Fonts.text_count && i < FAKE_MAX_TEXTS; i++) {
        const char *const text = fake_Fonts.texts[i];
        CHECK_EQ_INT(strlen(text), 61);
        CHECK_EQ_INT(memcmp(text, "日本語", 9), 0);
        CHECK(strchr(text, '\r') == nullptr);
        CHECK(strchr(text, '\n') == nullptr);
    }
}

static void M_Save(
    const char *const directory, const char *const name,
    const void *const bytes, const size_t size)
{
    char *const path = TestDir_Join(directory, name);
    TestDir_Write(path, bytes, size);
    Mem_Free(path);
}

static void M_Files(const char *const directory, const uint8_t invalid)
{
    const size_t plane = 256 / 8 * 72;
    const size_t size = 16 + plane * 5 * 5;
    uint8_t *const logo = Mem_AllocZ(size);
    logo[0] = (uint8_t)plane;
    logo[1] = plane >> 8;
    logo[3] = 1;
    logo[4] = 72;
    logo[10] = 5;
    M_Save(directory, "LOGO.CD2", logo, size);
    logo[10] = invalid == 1 ? 2 : 1;
    M_Save(directory, "LOGO5.CDG", logo, 16 + plane * 5 * logo[10]);
    Mem_Free(logo);
    const uint8_t palette[48] = { 1, 2, 3 };
    M_Save(directory, "LOGO0.RGB", palette, 48);
    M_Save(directory, "LOGO1.RGB", palette, invalid == 2 ? 47 : 48);
    char lines[1980];
    memset(lines, ' ', sizeof(lines));
    for (size_t row = 0; row < 33; row++) {
        const uint8_t japanese[] = { 0x93, 0xfa, 0x96, 0x7b, 0x8c, 0xea };
        memcpy(lines + row * 60, japanese, sizeof(japanese));
        lines[row * 60 + 58] = '\r';
        lines[row * 60 + 59] = '\n';
    }
    if (invalid == 4) {
        lines[57] = (char)0x81;
    }
    for (size_t character = 0; character < 9; character++) {
        char name[16];
        snprintf(name, sizeof(name), "@%02zuTX.TXT", character);
        M_Save(directory, name, lines, invalid == 3 ? 1979 : sizeof(lines));
    }
}

TEST(loads_all_winner_captions_as_unicode_at_the_file_boundary)
{
    char *const directory = TestDir_Prepare("complete");
    M_Files(directory, 0);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    ARENA arena;
    Arena_Create(&arena, "winner assets", 2 * 1024 * 1024);
    WINNER_ASSETS assets;
    memset(&fake_Fonts, 0, sizeof(fake_Fonts));
    CHECK(Result_Ignore(
        WinnerAssets_Load(files, nullptr, Arena_Allocator(&arena), &assets)));
    CHECK_EQ_INT(fake_Fonts.text_count, 297);
    M_CheckLines();
    CHECK_EQ_INT(assets.logo.count, 5);
    CHECK_EQ_INT(assets.final_logo.count, 1);
    CHECK_EQ_INT(assets.palette[0][0].red, 17);
    CHECK_EQ_INT(assets.palette[1][0].blue, 51);
    Vfs_Destroy(files);
    Arena_Free(&arena);
    Mem_Free(directory);
}

TEST(rejects_incomplete_banks_palettes_messages_and_cp932_sequences)
{
    for (uint8_t invalid = 1; invalid <= 4; invalid++) {
        char *const directory = TestDir_Prepare("invalid");
        M_Files(directory, invalid);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
        ARENA arena;
        Arena_Create(&arena, "winner assets", 2 * 1024 * 1024);
        WINNER_ASSETS assets;
        memset(&fake_Fonts, 0, sizeof(fake_Fonts));
        CHECK(!Result_Ignore(WinnerAssets_Load(
            files, nullptr, Arena_Allocator(&arena), &assets)));
        M_CheckLines();
        Vfs_Destroy(files);
        Arena_Free(&arena);
        Mem_Free(directory);
    }
}
