#include "tests/test.h"
#include "tests/test_allocator.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"

#include "core/base/string.h"
#include "core/text/font_registry.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static uint8_t m_Bytes[65536];
static const char *m_Missing;
static bool m_BadEye;

static void M_Word(const size_t offset, const uint16_t value)
{
    m_Bytes[offset] = (uint8_t)value;
    m_Bytes[offset + 1] = (uint8_t)(value >> 8);
}

static size_t M_Bfnt(const char *const name)
{
    uint16_t width = 16;
    uint16_t height = 16;
    uint16_t count = 1;
    if (Str_EqualIgnoreCase(name, "GAMEFT.BFT")) {
        count = 256;
    } else if (
        Str_EqualIgnoreCase(name, "MIKO.BFT")
        || Str_EqualIgnoreCase(name, "MARI.BFT")) {
        width = 32;
        height = 48;
        count = 3;
    } else if (Str_EqualIgnoreCase(name, "MIKOD.BFT")) {
        width = height = 48;
    } else if (Str_EqualIgnoreCase(name, "MIKO32.BFT")) {
        width = height = 32;
        count = 24;
    } else if (Str_EqualIgnoreCase(name, "MIKO16.BFT")) {
        count = 100;
    }
    const bool gaiji = Str_EqualIgnoreCase(name, "GAMEFT.BFT");
    memcpy(m_Bytes, "BFNT\x1a", 5);
    m_Bytes[5] = gaiji ? 0 : 0x83;
    M_Word(8, width);
    M_Word(10, height);
    M_Word(14, count - 1);
    if (!gaiji) {
        memset(m_Bytes + 32, 17, 48);
    }
    return 32 + (gaiji ? 0 : 48)
        + (size_t)width * height * count / (gaiji ? 8 : 2);
}

static size_t M_Cdg(const char *const name)
{
    uint16_t height = 176;
    uint16_t width =
        m_BadEye && Str_EqualIgnoreCase(name, "EYE4.CDG") ? 376 : 384;
    if (Str_StartsWith(name, "bb")) {
        height = 274;
    } else if (Str_EqualIgnoreCase(name, "ST04.CDG")) {
        width = 96;
        height = 80;
    } else if (Str_EqualIgnoreCase(name, "ST04BK.CDG")) {
        width = 288;
        height = 256;
    } else if (Str_StartsWith(name, "st03")) {
        width = height = 256;
    } else if (Str_StartsWith(name, "st06")) {
        height = 192;
    } else if (Str_StartsWith(name, "st")) {
        height = Str_StartsWith(name, "st00") ? 128 : 112;
    }
    const uint16_t plane = width / 8 * height;
    M_Word(0, plane);
    M_Word(2, width);
    M_Word(4, height);
    M_Word(8, width / 32);
    m_Bytes[10] = 1;
    return 16 + (size_t)plane * 4;
}

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    return Str_StartsWith(path, "main/")
        && (m_Missing == nullptr || !Str_EqualIgnoreCase(path + 5, m_Missing));
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    const char *const name = path + 5;
    CHECK(!Str_EqualIgnoreCase(name, "ST04.BMT"));
    CHECK(!Str_EqualIgnoreCase(name, "ST06.BMT"));
    memset(m_Bytes, 0, sizeof(m_Bytes));
    size_t size;
    if (Str_EndsWith(name, ".bft") || Str_EndsWith(name, ".bmt")) {
        size = M_Bfnt(name);
    } else if (Str_EndsWith(name, ".cdg")) {
        size = M_Cdg(name);
    } else if (Str_EndsWith(name, ".rgb")) {
        size = 48;
    } else if (Str_EndsWith(name, ".rec")) {
        size = 8000;
        m_Bytes[4000] = 45;
    } else if (Str_EndsWith(name, ".mpn")) {
        memcpy(m_Bytes, "MPTN", 4);
        size = 54 + 128;
    } else if (Str_EndsWith(name, ".map")) {
        size = 328;
        M_Word(0, 320);
        for (size_t row = 0; row < 5; row++) {
            for (size_t column = 0; column < 24; column++) {
                M_Word(8 + row * 64 + column * 2, 72);
            }
        }
    } else if (Str_EndsWith(name, ".std")) {
        size = 32;
        M_Word(0, size - 2);
        m_Bytes[2] = 5;
        m_Bytes[8] = 6;
        memset(m_Bytes + 9, 1, 5);
        m_Bytes[15] = 1;
        m_Bytes[16] = 1;
        M_Word(19, 60000);
        m_Bytes[21] = 1;
        m_Bytes[27] = 0xff;
    } else {
        CHECK(Str_EndsWith(name, ".bb"));
        size = Str_EqualIgnoreCase(name, "TXT2.BB") ? 1024 : 2048;
    }
    Reader_OpenBuffer(out, m_Bytes, size, path);
    return OK;
}

static void M_Close(VFS_SOURCE *source)
{
}

static const VFS_SOURCE_FUNCS m_Functions = {
    .contains = M_Contains,
    .open = M_Open,
    .close = M_Close,
};

static VFS_SOURCE m_Source = {
    .name = "authored MAIN assets",
    .funcs = &m_Functions,
};

TEST(immutable_assets_load_all_banks_and_unwind_deep_failures)
{
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "authored gameplay font", rom, 288768);
    Mem_Free(rom);
    TEXT_FONT font;
    CHECK(Result_Ignore(Fonts_Load(&font)));
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &m_Source, 0);
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    Palette_Init(Video_SetDac);
    Palette_SetToneQuiet(37);
    const PALETTE_STATE palette = *g_Palette;
    Random_Seed(777);
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    const RANDOM_STATE random = *g_Random;
    for (size_t variant = 0; variant < 14; variant++) {
        m_Missing = variant == 1 //
            ? "DEMO4.REC"
            : variant == 2 //
                ? "ST02.BB"
                : variant == 4 //
                    ? "ST03BK2.CDG"
                    : variant == 5 //
                        ? "ST03.STD"
                        : variant == 6 //
                            ? "ST04.CDG"
                            : variant == 7 //
                                ? "ST04BK.CDG"
                                : variant == 8 //
                                    ? "ST06B.BB"
                                    : variant == 9 //
                                        ? "ST06BK2.CDG"
                                        : variant == 10 //
                                            ? "ST06.STD"
                                            : variant == 11 //
                                                ? "ST06.MPN"
                                                : variant == 12 //
                                                    ? "ST06.MAP"
                                                    : variant == 13 //
                                                        ? "ST06.BFT"
                                                        : nullptr;
        m_BadEye = variant == 3;
        GAMEPLAY_ASSETS assets;
        const RESULT result =
            GameplayAssets_Load(files, &font, &memory.allocator, &assets);
        if (variant == 0) {
            const bool success = Result_Log(result, LOG_LEVEL_ERROR);
            CHECK(success);
            if (!success) {
                continue;
            }
            CHECK(assets.font == &font);
            CHECK_EQ_INT(assets.small_patterns.count, 100);
            CHECK(assets.small_patterns.has_palette);
            CHECK_EQ_INT(assets.heroes[1].height, 48);
            CHECK_EQ_INT(assets.eyes[4].width, 384);
            CHECK_EQ_INT(assets.stages[2].boss.backdrop.height, 112);
            CHECK_EQ_INT(assets.stages[3].boss.backdrop.width, 256);
            CHECK_EQ_INT(assets.stages[3].boss.alternate_backdrop.height, 256);
            CHECK(
                assets.stages[3].boss.backdrop.pixels
                != assets.stages[3].boss.alternate_backdrop.pixels);
            CHECK_EQ_INT(assets.stages[4].stars.width, 96);
            CHECK_EQ_INT(assets.stages[4].stars.height, 80);
            CHECK_EQ_INT(assets.stages[4].boss.backdrop.width, 288);
            CHECK(assets.stages[4].boss.intro.bytes == nullptr);
            CHECK(assets.stages[STAGE_EXTRA].boss.intro.bytes == nullptr);
            CHECK_EQ_INT(assets.stages[STAGE_EXTRA].boss.backdrop.height, 192);
            CHECK_EQ_INT(
                assets.stages[STAGE_EXTRA].boss.alternate_backdrop.height, 192);
            CHECK_EQ_INT(assets.demos[3].focus[0], 45);
        } else {
            CHECK(!Result_Ignore(result));
            const GAMEPLAY_ASSETS empty = {};
            CHECK_EQ_INT(memcmp(&empty, &assets, sizeof(assets)), 0);
        }
        CHECK_EQ_INT(memcmp(&palette, g_Palette, sizeof(palette)), 0);
        CHECK_EQ_INT(memcmp(&random, g_Random, sizeof(random)), 0);
        GameplayAssets_Free(&assets, &memory.allocator);
        GameplayAssets_Free(&assets, &memory.allocator);
        CHECK_EQ_INT(memory.live_blocks, 0);
        CHECK_EQ_INT(memory.size_errors, 0);
    }
    Vfs_Destroy(files);
    Fonts_Free(&font);
    FontRegistry_Reset(false);
}
