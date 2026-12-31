#include "tests/test.h"
#include "th05/assets/loaders/gameplay.h"

#include "core/base/arena.h"
#include "core/base/string.h"
#include "core/text/font_registry.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <stdio.h>

// Serves small authored files in every MAIN format: all of them, or with
// m_Partial only ZUN.COM's gaiji, EYE.RGB and EYE.CDG, which open MAIN's
// load. Records the last path asked for, which the VFS lowercases.
static uint8_t m_Bytes[65536];
static uint16_t m_EyeHeight;
static char m_LastPath[64];
static bool m_Partial;
static const char *m_Missing;

static void M_Word(const size_t offset, const uint16_t value)
{
    m_Bytes[offset] = (uint8_t)value;
    m_Bytes[offset + 1] = (uint8_t)(value >> 8);
}

static size_t M_ZunCom(void)
{
    const size_t member = 0x400;
    const size_t pixels = member + 0xb9;
    const size_t end = pixels + 256 * 16 * 2;
    m_Bytes[0x20e] = 2;
    memcpy(&m_Bytes[0x210], "-O      -G      ", 16);
    const uint16_t offsets[] = { 0x350, member - 0x2f, end - 0x2f };
    for (size_t i = 0; i < ARRAY_SIZE(offsets); i++) {
        M_Word(0x310 + i * 2, offsets[i]);
    }
    m_Bytes[member + 7] = 0xbe;
    m_Bytes[member + 8] = 0xb9;
    m_Bytes[member + 9] = 0x01;
    return end;
}

static size_t M_Eye(void)
{
    const uint16_t plane = (uint16_t)(288 / 8 * m_EyeHeight);
    M_Word(0, plane);
    M_Word(2, 288);
    M_Word(4, m_EyeHeight);
    M_Word(8, 288 / 32);
    m_Bytes[10] = 1;
    m_Bytes[11] = CDG_COLORS;
    return 16 + (size_t)plane * 4;
}

// A CDG of one 4-plane image.
static size_t M_Cdg(const uint16_t width, const uint16_t height)
{
    const uint16_t plane = (uint16_t)(width / 8 * height);
    M_Word(0, plane);
    M_Word(2, width);
    M_Word(4, height);
    M_Word(8, width / 32);
    m_Bytes[10] = 1;
    m_Bytes[11] = CDG_COLORS;
    return 16 + (size_t)plane * 4;
}

// A 4-bit BFNT with a palette, of the shape MAIN checks for each name.
static size_t M_Bfnt(const char *const name)
{
    uint16_t width = 32;
    uint16_t height = 32;
    uint16_t count = 36;
    if (Str_EqualIgnoreCase(name, "MIKOD.BFT")) {
        width = height = 48;
        count = 1;
    } else if (Str_EqualIgnoreCase(name, "MIKO32.BFT")) {
        count = 16;
    } else if (
        Str_EqualIgnoreCase(name, "MIKO16.BFT")
        || Str_EqualIgnoreCase(name, "ST06_16.BFT")) {
        width = height = 16;
        count = 143;
    } else if (Str_EndsWith(name, "16.bft")) {
        width = height = 16;
        count = 16;
    } else if (
        Str_EqualIgnoreCase(name, "REIMU.BFT")
        || Str_EqualIgnoreCase(name, "MARI.BFT")
        || Str_EqualIgnoreCase(name, "MIMA.BFT")
        || Str_EqualIgnoreCase(name, "YUKA.BFT")) {
        height = 48;
        count = 3;
    }
    memcpy(m_Bytes, "BFNT\x1a", 5);
    m_Bytes[5] = 0x83;
    M_Word(8, width);
    M_Word(10, height);
    M_Word(14, count - 1);
    memset(m_Bytes + 32, 17, 48);
    return 32 + 48 + (size_t)width * height * count / 2;
}

// An STD with three titles, five map sections at speed 1 and one script
// of one byte, then a pad byte and frame 0, which ends the waves.
static size_t M_Std(void)
{
    static const char std[] = "A\0B\0C\0\5\0\0\0\0\0\6\1\1\1\1\1\0\1\1\0\0\0\0";
    const size_t size = sizeof(std) - 1;
    M_Word(0, (uint16_t)size);
    memcpy(m_Bytes + 2, std, size);
    return 2 + size;
}

// A MAP of one section whose cells all address tile 0.
static size_t M_Map(void)
{
    M_Word(0, 320);
    for (size_t row = 0; row < 5; row++) {
        for (size_t column = 0; column < 24; column++) {
            M_Word(8 + row * 64 + column * 2, 72);
        }
    }
    return 8 + 320;
}

// Writes an empty one-bit BMP of the 96 by 8 point-number sheet.
static size_t M_PointNumbers(void)
{
    static const uint8_t header[62] = {
        'B', 'M', 158, 0, 0, 0, 0, 0, 0, 0, 62,  0,   0,   0, 40, 0,
        0,   0,   96,  0, 0, 0, 8, 0, 0, 0, 1,   0,   1,   0, 0,  0,
        0,   0,   96,  0, 0, 0, 0, 0, 0, 0, 0,   0,   0,   0, 0,  0,
        0,   0,   0,   0, 0, 0, 0, 0, 0, 0, 255, 255, 255, 0,
    };
    memcpy(m_Bytes, header, sizeof(header));
    return 158;
}

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    if (m_Partial) {
        return Str_EqualIgnoreCase(path, FONT_ASSETS_GAIJI_FILE)
            || Str_EqualIgnoreCase(path, "main/EYE.RGB")
            || Str_EqualIgnoreCase(path, "main/EYE.CDG");
    }
    return m_Missing == nullptr || !Str_EqualIgnoreCase(path, m_Missing);
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    memset(m_Bytes, 0, sizeof(m_Bytes));
    const char *const name = Str_StartsWith(path, "main/") ? path + 5 : path;
    size_t size = 48;
    if (Str_EqualIgnoreCase(path, FONT_ASSETS_GAIJI_FILE)) {
        size = M_ZunCom();
    } else if (Str_EqualIgnoreCase(path, "pointnum.bmp")) {
        size = M_PointNumbers();
    } else if (Str_EqualIgnoreCase(name, "EYE.CDG")) {
        size = M_Eye();
    } else if (Str_EndsWith(name, ".cdg")) {
        size = M_Cdg(384, 64);
    } else if (Str_EndsWith(name, ".bb")) {
        size = 2048;
    } else if (
        Str_EndsWith(name, ".bft") || Str_EndsWith(name, ".bmt")
        || Str_EndsWith(name, ".bb1") || Str_EndsWith(name, ".bb2")
        || Str_EndsWith(name, ".bb3") || Str_EndsWith(name, ".bb4")) {
        size = M_Bfnt(name);
    } else if (Str_EndsWith(name, ".mpn")) {
        memcpy(m_Bytes, "MPTN", 4);
        size = 54 + 128;
    } else if (Str_EndsWith(name, ".map")) {
        size = M_Map();
    } else if (Str_EndsWith(name, ".std")) {
        size = M_Std();
    } else if (Str_EndsWith(name, ".rec")) {
        const bool extra = Str_EqualIgnoreCase(name, "DEMO4.REC");
        size = extra ? 2 * 20000 : 2 * 5000;
        m_Bytes[size / 2 + 7] = 45;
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

// Records each path that the loader asks for, served or not.
static bool M_Record(const VFS_SOURCE *source, const char *const path)
{
    snprintf(m_LastPath, sizeof(m_LastPath), "%s", path);
    return false;
}

static const VFS_SOURCE_FUNCS m_RecordFunctions = {
    .contains = M_Record,
    .open = M_Open,
    .close = M_Close,
};

static VFS_SOURCE m_RecordSource = {
    .name = "recorded MAIN paths",
    .funcs = &m_RecordFunctions,
};

TEST(load_checks_the_eye_and_stops_at_the_first_missing_file)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &m_RecordSource, 1);
    Vfs_MountSource(files, "", &m_Source, 0);
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 16 * 1024 * 1024);
    const PALETTE_STATE palette = *g_Palette;
    Random_Seed(777);
    const RANDOM_STATE random = *g_Random;
    const TEXT_FONT font = {};
    m_Partial = true;
    const uint16_t heights[] = { 176, 130 };
    const char *const last[] = { "main/eye.cdg", "main/reimu.bft" };
    for (size_t i = 0; i < ARRAY_SIZE(heights); i++) {
        m_EyeHeight = heights[i];
        GAMEPLAY_ASSETS assets;
        const RESULT result = GameplayAssets_Load(
            files, &font, Arena_Allocator(&memory), &assets);
        CHECK(!Result_Ignore(result));
        CHECK_EQ_STR(m_LastPath, last[i]);
        CHECK_EQ_INT(memcmp(&palette, g_Palette, sizeof(palette)), 0);
        CHECK_EQ_INT(memcmp(&random, g_Random, sizeof(random)), 0);
    }
    m_Partial = false;
    Vfs_Destroy(files);
    Arena_Free(&memory);
}

TEST(load_reads_every_main_format_and_stops_at_any_missing_file)
{
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "authored gameplay font", rom, 288768);
    Mem_Free(rom);
    TEXT_FONT font;
    CHECK(Result_Ignore(FontAssets_Load(&font)));
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &m_Source, 0);
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 256 * 1024 * 1024);
    m_EyeHeight = 130;
    const PALETTE_STATE palette = *g_Palette;
    Random_Seed(777);
    const RANDOM_STATE random = *g_Random;
    const char *const missing[] = {
        nullptr,          "main/demo4.rec",
        "main/st06.std",  "main/st05bk2.cdg",
        "main/st05.bb4",  "main/st04.bb",
        "main/st06.mpn",  "main/st05.map",
        "main/st00.bmt",  "main/bb3.cdg",
        "main/ls00.bb",   "main/txt2.bb",
        "main/bomb3.bft", "main/yuka16.bft",
        "main/demo5.rec", "main/st06_16.bft",
        "pointnum.bmp",
    };
    for (size_t variant = 0; variant < ARRAY_SIZE(missing); variant++) {
        m_Missing = missing[variant];
        GAMEPLAY_ASSETS assets;
        const RESULT result = GameplayAssets_Load(
            files, &font, Arena_Allocator(&memory), &assets);
        CHECK_EQ_INT(memcmp(&palette, g_Palette, sizeof(palette)), 0);
        CHECK_EQ_INT(memcmp(&random, g_Random, sizeof(random)), 0);
        if (variant != 0) {
            CHECK(!Result_Ignore(result));
            continue;
        }
        const bool success = Result_Log(result, LOG_LEVEL_ERROR);
        CHECK(success);
        if (!success) {
            continue;
        }
        CHECK(assets.font == &font);
        CHECK_EQ_INT(assets.eye.height, 130);
        CHECK_EQ_INT(assets.heroes[CHARACTER_YUUKA].height, 48);
        CHECK_EQ_INT(assets.death.width, 48);
        CHECK_EQ_INT(assets.large_patterns.count, 16);
        // Each character's 16 shots, then the 143 shared images.
        CHECK_EQ_INT(assets.small_patterns[CHARACTER_MIMA].count, 159);
        CHECK(assets.small_patterns[CHARACTER_MIMA].has_palette);
        CHECK(
            assets.bombs[CHARACTER_YUUKA].patterns == &assets.bomb_patterns[1]);
        CHECK(
            assets.bombs[CHARACTER_MIMA].patterns == &assets.bomb_patterns[0]);
        CHECK_EQ_INT(assets.bombs[CHARACTER_REIMU].first, GAMEPLAY_BOMB_FIRST);
        CHECK_EQ_INT(assets.stages[STAGE_ONE].boss.sprite_banks, 1);
        CHECK_EQ_INT(assets.stages[STAGE_SIX].boss.sprite_banks, 4);
        CHECK_EQ_INT(assets.stages[STAGE_SIX].tiles.count, 0);
        CHECK_EQ_INT(assets.stages[STAGE_SIX].boss.intro.count, 0);
        CHECK_EQ_INT(
            assets.stages[STAGE_SIX].boss.alternate_backdrop.width, 384);
        CHECK_EQ_INT(assets.stages[STAGE_EXTRA].boss.backdrop.count, 0);
        CHECK_EQ_INT(assets.stages[STAGE_EXTRA].tiles.count, 1);
        CHECK_EQ_INT(assets.stages[STAGE_TWO].map.count, 1);
        CHECK_EQ_INT(assets.stages[STAGE_TWO].script.order_count, 5);
        CHECK_EQ_STR(assets.stages[STAGE_TWO].script.boss_song_title, "C");
        CHECK_EQ_INT(assets.demos[0].frame_count, 5000);
        CHECK_EQ_INT(assets.demos[0].focus[7], 45);
        CHECK_EQ_INT(assets.demos[SESSION_DEMO_COUNT - 1].frame_count, 20000);
        CHECK_EQ_INT(assets.extra_demo_end.frame_count, 5000);
        CHECK_EQ_INT(assets.extra_patterns.count, 143);
    }
    m_Missing = nullptr;
    Vfs_Destroy(files);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
    Arena_Free(&memory);
}
