#include "tests/test.h"
#include "tests/test_dir.h"
#include "th05/settings.h"

#include "core/base/memory.h"

#include <string.h>

static SETTINGS M_Native(void)
{
    return (SETTINGS) {
        .difficulty = 3,
        .lives = 6,
        .bombs = 0,
        .music = 0,
        .sound_effects = 2,
        .turbo = false,
        .setup_complete = true,
    };
}

// Imports from a MIKO.CFG of size bytes, or from no MIKO.CFG when bytes is
// nullptr.
static RESULT M_Import(
    const char *const name, const uint8_t *const bytes, const size_t size,
    SETTINGS *const out)
{
    char *const directory = TestDir_Prepare(name);
    char *const path = TestDir_Join(directory, "MIKO.CFG");
    if (bytes != nullptr) {
        TestDir_Write(path, bytes, size);
    }
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Log(
        Vfs_MountDir(files, "", directory, 0, false), LOG_LEVEL_ERROR));
    VFS *const user_files = Vfs_Create(&g_HeapAllocator);
    const RESULT result = Settings_ImportOriginal(files, user_files, out);
    Vfs_Destroy(user_files);
    Vfs_Destroy(files);
    Mem_Free(path);
    Mem_Free(directory);
    return result;
}

static void M_Checksum(uint8_t bytes[10])
{
    uint8_t sum = 0;
    for (size_t i = 0; i < 6; i++) {
        sum = (uint8_t)(sum + bytes[i]);
    }
    bytes[9] = sum;
}

static void M_CheckFactory(const SETTINGS *const settings)
{
    CHECK_EQ_INT(settings->difficulty, 1);
    CHECK_EQ_INT(settings->lives, 3);
    CHECK_EQ_INT(settings->bombs, 3);
    CHECK_EQ_INT(settings->music, 1);
    CHECK_EQ_INT(settings->sound_effects, 1);
    CHECK(settings->turbo);
    CHECK(!settings->setup_complete);
}

TEST(defaults_allow_three_bombs)
{
    Settings_Reset();
    CHECK_EQ_INT(g_Settings->difficulty, 1);
    CHECK_EQ_INT(g_Settings->lives, 3);
    CHECK_EQ_INT(g_Settings->bombs, 3);
    CHECK_EQ_INT(g_Settings->music, 2);
    CHECK_EQ_INT(g_Settings->sound_effects, 1);
    CHECK(g_Settings->turbo);
    CHECK(!g_Settings->setup_complete);
}

TEST(missing_record_gives_the_factory_options)
{
    SETTINGS settings = M_Native();
    CHECK(Result_Log(
        M_Import("missing", nullptr, 0, &settings), LOG_LEVEL_ERROR));
    M_CheckFactory(&settings);
}

TEST(valid_record_replaces_the_options)
{
    uint8_t bytes[10] = { 2, 5, 3, 2, 2, 0, 0x34, 0x12, 0, 0 };
    M_Checksum(bytes);
    SETTINGS settings = M_Native();
    CHECK(Result_Log(
        M_Import("valid", bytes, sizeof(bytes), &settings), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(settings.difficulty, 2);
    CHECK_EQ_INT(settings.lives, 5);
    CHECK_EQ_INT(settings.bombs, 3);
    CHECK_EQ_INT(settings.music, 2);
    CHECK_EQ_INT(settings.sound_effects, 2);
    CHECK(!settings.turbo);
    CHECK(settings.setup_complete);
}

TEST(setup_rank_keeps_the_options_and_requests_setup)
{
    uint8_t bytes[10] = { 0xff, 4, 1, 0, 1, 1 };
    M_Checksum(bytes);
    SETTINGS settings = M_Native();
    CHECK(Result_Log(
        M_Import("setup", bytes, sizeof(bytes), &settings), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(settings.difficulty, 1);
    CHECK_EQ_INT(settings.lives, 4);
    CHECK_EQ_INT(settings.bombs, 1);
    CHECK(!settings.setup_complete);
}

TEST(any_out_of_range_option_gives_the_factory_options)
{
    const uint8_t valid[10] = { 1, 3, 3, 1, 1, 1 };
    const struct {
        size_t field;
        uint8_t value;
    } cases[] = {
        { 0, 4 }, { 1, 0 }, { 1, 7 }, { 2, 4 }, { 3, 3 }, { 4, 3 }, { 5, 2 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        uint8_t bytes[10] = {};
        memcpy(bytes, valid, sizeof(bytes));
        bytes[cases[i].field] = cases[i].value;
        M_Checksum(bytes);
        SETTINGS settings = M_Native();
        CHECK(Result_Log(
            M_Import("range", bytes, sizeof(bytes), &settings),
            LOG_LEVEL_ERROR));
        M_CheckFactory(&settings);
    }
}

TEST(wrong_checksum_or_short_record_gives_the_factory_options)
{
    uint8_t bytes[10] = { 2, 5, 3, 2, 2, 0 };
    M_Checksum(bytes);
    bytes[9]++;
    SETTINGS settings = M_Native();
    CHECK(Result_Log(
        M_Import("checksum", bytes, sizeof(bytes), &settings),
        LOG_LEVEL_ERROR));
    M_CheckFactory(&settings);
    bytes[9]--;
    settings = M_Native();
    CHECK(Result_Log(M_Import("short", bytes, 9, &settings), LOG_LEVEL_ERROR));
    M_CheckFactory(&settings);
}

TEST(native_config_keeps_the_settings)
{
    char *const directory = TestDir_Prepare("native");
    char *const path = TestDir_Join(directory, "config.ini");
    TestDir_Write(path, "", 0);
    VFS *const user_files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Log(
        Vfs_MountDir(user_files, "", directory, 0, false), LOG_LEVEL_ERROR));
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    SETTINGS settings = M_Native();
    CHECK(Result_Log(
        Settings_ImportOriginal(files, user_files, &settings),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(settings.difficulty, 3);
    CHECK_EQ_INT(settings.lives, 6);
    CHECK_EQ_INT(settings.bombs, 0);
    CHECK(!settings.turbo);
    CHECK(settings.setup_complete);
    Vfs_Destroy(files);
    Vfs_Destroy(user_files);
    Mem_Free(path);
    Mem_Free(directory);
}
