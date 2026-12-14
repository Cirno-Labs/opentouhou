#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/loaders/gameplay.h"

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
    PICTURE picture = {
        .bytes = { 'P', 'i', 0x1a, 0, 0x80, 1, 2, 4, 'P', 'C', '9', '8' },
    };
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

static void M_Font(TEXT_FONT *const font)
{
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "generated battle assets", rom, 288768);
    Mem_Free(rom);
    CHECK(Result_Ignore(FontAssets_Load(font)));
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

static void M_SavePicture(
    const char *const directory, const char *const name, const uint16_t width,
    const uint16_t height)
{
    const PICTURE picture = M_Picture(width, height);
    M_Save(directory, name, picture.bytes, 18 + (picture.bits + 7) / 8);
}

// The cases of the invalid test: each breaks one file of the complete set.
enum {
    M_VALID,
    M_SHORT_PLAYER_BANK,
    M_SHORT_PORTRAIT,
    M_SHORT_RINGS,
    M_SHORT_FORMATIONS,
    M_NARROW_FRAME,
    M_MISSING_SHOT,
    M_INVALID_COUNT,
};

// Writes the file of the set that case breaks, broken or whole. The last
// palette's files are the ones that break, so a load reads every other
// file first.
static void M_File(
    const char *const directory, const uint8_t which, const bool broken)
{
    switch (which) {
    case M_SHORT_PLAYER_BANK:
        M_Bank(directory, "17CH.BF2", 32, 32, broken ? 8 : 9, 4, 17 % 15 + 1);
        break;
    case M_SHORT_PORTRAIT: {
        uint8_t *const portrait = Mem_AllocZ(33120);
        portrait[0] = portrait[6624] = 0x80;
        M_Save(directory, "17EX.MRS", portrait, broken ? 33119 : 33120);
        Mem_Free(portrait);
        break;
    }
    case M_SHORT_RINGS:
        M_Bank(directory, "ZIKICW.BF2", 32, 16, broken ? 15 : 16, 4, 3);
        break;
    case M_SHORT_FORMATIONS: {
        const uint8_t scripts[] = { 10, 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0 };
        const size_t size = broken ? sizeof(scripts) - 1 : sizeof(scripts);
        M_Save(directory, "ENEDAT.DAT", scripts, size);
        break;
    }
    case M_NARROW_FRAME:
        M_SavePicture(directory, "EN2.PI", broken ? 320 : 640, 48);
        break;
    case M_MISSING_SHOT: {
        char *const path = TestDir_Join(directory, "17EX.PI");
        if (broken) {
            remove(path);
        } else {
            M_SavePicture(directory, "17EX.PI", 320, 128);
        }
        Mem_Free(path);
        break;
    }
    default:
        break;
    }
}

// Writes the complete set of battle files into directory.
static void M_Files(const char *const directory)
{
    uint8_t *const portrait = Mem_AllocZ(33120);
    portrait[0] = portrait[6624] = 0x80;
    for (uint8_t i = 0; i < 17; i++) {
        char name[16];
        snprintf(name, sizeof(name), "%02u16.PI", i);
        M_SavePicture(directory, name, 320, 16);
        snprintf(name, sizeof(name), "%02uEX.PI", i);
        const uint16_t height = i < 2 || (i >= 10 && i <= 13) ? 144 : 128;
        M_SavePicture(directory, name, 320, height);
        snprintf(name, sizeof(name), "%02uCH.BF2", i);
        M_Bank(directory, name, 32, 32, 9, 4, (uint8_t)(i % 15 + 1));
        snprintf(name, sizeof(name), "%02uBM.MRS", i);
        M_Save(directory, name, portrait, 33120);
        snprintf(name, sizeof(name), "%02uEX.MRS", i);
        M_Save(directory, name, portrait, 33120);
    }
    M_SavePicture(directory, "1716.PI", 320, 16);
    M_Save(directory, "17BM.MRS", portrait, 33120);
    Mem_Free(portrait);
    M_Bank(directory, "LOSE.BF2", 64, 32, 4, 4, 1);
    M_Bank(directory, "ROUND.BF2", 32, 16, 22, 4, 2);
    M_Bank(directory, "GAMEFT.BFT", 16, 16, 256, 1, 0x80);
    for (uint8_t which = M_VALID + 1; which < M_INVALID_COUNT; which++) {
        M_File(directory, which, false);
    }
}

TEST(
    loads_all_palette_selections_and_common_battle_resources_into_owned_storage)
{
    char *const directory = TestDir_Prepare("complete");
    M_Files(directory);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    ARENA arena;
    Arena_Create(&arena, "battle assets", 16 * 1024 * 1024);
    TEXT_FONT font;
    M_Font(&font);
    GAMEPLAY_ASSETS assets;
    CHECK(Result_Ignore(
        GameplayAssets_Load(files, &font, Arena_Allocator(&arena), &assets)));
    Vfs_Destroy(files);
    for (uint8_t i = 0; i < 18; i++) {
        CHECK_EQ_INT(assets.players[i].count, 9);
        CHECK_EQ_INT(assets.players[i].pixels[1], i % 15 + 1);
        SPRITE_PIXEL pixel;
        CHECK(Result_Ignore(
            SpriteAssets_GetPixel(&assets.bombs[i], 0, 0, 183, &pixel)));
        CHECK(pixel.active && pixel.clear);
        CHECK_EQ_INT(pixel.color, 1);
        CHECK(Result_Ignore(
            SpriteAssets_GetPixel(&assets.portraits[i], 0, 0, 183, &pixel)));
        CHECK(pixel.active && pixel.clear);
        CHECK_EQ_INT(pixel.color, 1);
    }
    CHECK_EQ_INT(assets.frame.width, 640);
    CHECK_EQ_INT(assets.frame.height, 48);
    CHECK_EQ_INT(assets.frame.pixels[0], 1);
    CHECK_EQ_INT(assets.frame.pixels[1], 14);
    for (uint8_t i = 0; i < 18; i++) {
        CHECK_EQ_INT(assets.shots[i][0].width, 320);
        CHECK_EQ_INT(assets.shots[i][0].height, 16);
        CHECK_EQ_INT(
            assets.shots[i][1].height,
            i < 2 || (i >= 10 && i <= 13) ? 144 : 128);
        CHECK_EQ_INT(assets.shots[i][1].pixels[0], 1);
    }
    CHECK_EQ_INT(assets.loss.width, 64);
    CHECK_EQ_INT(assets.round.count, 22);
    CHECK_EQ_INT(assets.rings.count, 16);
    CHECK_EQ_INT(assets.gaiji[0].rows[0], 0x8000);
    CHECK_EQ_INT(assets.formations.count, 2);
    CHECK_EQ_INT(assets.formations.items[1].scripts[0].size, 1);
    CHECK_EQ_INT(assets.formations.items[1].scripts[0].data[0], 0);
    FontAssets_Free(&font);
    Arena_Free(&arena);
    Mem_Free(directory);
}

TEST(rejects_invalid_late_palette_banks_common_patterns_and_formation_extents)
{
    // The cases share one complete set, and each breaks its file for its
    // load alone.
    char *const directory = TestDir_Prepare("invalid");
    M_Files(directory);
    for (uint8_t which = M_VALID + 1; which < M_INVALID_COUNT; which++) {
        M_File(directory, which, true);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
        ARENA arena;
        Arena_Create(&arena, "invalid battle assets", 16 * 1024 * 1024);
        TEXT_FONT font;
        M_Font(&font);
        GAMEPLAY_ASSETS assets;
        CHECK(!Result_Ignore(GameplayAssets_Load(
            files, &font, Arena_Allocator(&arena), &assets)));
        Vfs_Destroy(files);
        FontAssets_Free(&font);
        Arena_Free(&arena);
        M_File(directory, which, false);
    }
    Mem_Free(directory);
}

// Loads the battle banks of the complete set in directory, with enedat as
// ENEDAT.DAT, into arena.
static bool M_LoadFormations(
    const char *const directory, const uint8_t *const enedat, const size_t size,
    ARENA *const arena, GAMEPLAY_ASSETS *const out)
{
    M_Save(directory, "ENEDAT.DAT", enedat, size);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    TEXT_FONT font;
    M_Font(&font);
    const ALLOCATOR *const allocator = Arena_Allocator(arena);
    const RESULT result = GameplayAssets_Load(files, &font, allocator, out);
    Vfs_Destroy(files);
    FontAssets_Free(&font);
    return Result_Ignore(result);
}

TEST(formations_keep_their_order_and_script_spans)
{
    uint8_t bytes[] = { 12, 0, 0, 0, 2, 0, 2, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0 };
    bytes[0] = sizeof(bytes) - 4;
    ARENA arena;
    Arena_Create(&arena, "formations", 16 * 1024 * 1024);
    char *const directory = TestDir_Prepare("order");
    M_Files(directory);
    GAMEPLAY_ASSETS assets;
    CHECK(M_LoadFormations(directory, bytes, sizeof(bytes), &arena, &assets));
    const FORMATIONS *const formations = &assets.formations;
    CHECK_EQ_INT(formations->count, 2);
    CHECK_EQ_INT(formations->items[0].count, 2);
    CHECK_EQ_INT(formations->items[0].scripts[0].size, 2);
    CHECK_EQ_INT(formations->items[0].scripts[0].data[0], 1);
    CHECK_EQ_INT(formations->items[0].scripts[1].data[0], 0);
    CHECK_EQ_INT(formations->items[1].count, 1);
    Arena_Free(&arena);
    Mem_Free(directory);
}

TEST(malformed_formations_fail_the_load)
{
    const uint8_t cases[][10] = {
        { 7, 0, 0, 0 },
        { 6, 0, 1, 0 },
        { 6, 0, 0, 0, 17, 0 },
        { 6, 0, 0, 0, 1, 0, 255 },
        { 6, 0, 0, 0, 1, 0, 3, 1, 2, 3 },
    };
    char *const directory = TestDir_Prepare("malformed");
    M_Files(directory);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ARENA arena;
        Arena_Create(&arena, "malformed formations", 16 * 1024 * 1024);
        GAMEPLAY_ASSETS assets;
        CHECK(!M_LoadFormations(
            directory, cases[i], sizeof(cases[i]), &arena, &assets));
        Arena_Free(&arena);
    }
    Mem_Free(directory);
}
