#include "tests/test.h"
#include "th05/assets/loaders/gameplay.h"

#include "core/base/arena.h"
#include "core/base/string.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <stdio.h>

// Serves ZUN.COM's gaiji, EYE.RGB and EYE.CDG, which open MAIN's load,
// and nothing after them; records the last path asked for, which the VFS
// lowercases.
static uint8_t m_Bytes[16 + 36 * 176 * 4];
static uint16_t m_EyeHeight;
static char m_LastPath[64];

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

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    return Str_EqualIgnoreCase(path, FONT_ASSETS_GAIJI_FILE)
        || Str_EqualIgnoreCase(path, "main/EYE.RGB")
        || Str_EqualIgnoreCase(path, "main/EYE.CDG");
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    memset(m_Bytes, 0, sizeof(m_Bytes));
    size_t size = 48;
    if (Str_EqualIgnoreCase(path, FONT_ASSETS_GAIJI_FILE)) {
        size = M_ZunCom();
    } else if (Str_EqualIgnoreCase(path, "main/EYE.CDG")) {
        size = M_Eye();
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
    Vfs_Destroy(files);
    Arena_Free(&memory);
}
