#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/loaders/saves.h"

#include <string.h>

typedef struct {
    char *original;
    char *user;
} FIXTURE;

static FIXTURE M_Open(void)
{
    return (FIXTURE) {
        .original = TestDir_Prepare("original"),
        .user = TestDir_Prepare("user"),
    };
}

static void M_Close(FIXTURE *const fixture)
{
    Mem_Free(fixture->original);
    Mem_Free(fixture->user);
}

static void M_Write(
    const char *const directory, const char *const name, const void *const data,
    const size_t size)
{
    char *const path = TestDir_Join(directory, name);
    TestDir_Write(path, data, size);
    Mem_Free(path);
}

static RESULT M_Import(FIXTURE *const fixture, SETTINGS *const settings)
{
    VFS *const original = Vfs_Create(&g_HeapAllocator);
    VFS *const user = Vfs_Create(&g_HeapAllocator);
    CHECK(
        Result_Ignore(Vfs_MountDir(original, "", fixture->original, 0, false)));
    CHECK(Result_Ignore(Vfs_MountDir(user, "", fixture->user, 0, false)));
    const RESULT result = Saves_ImportSettings(original, user, settings);
    CHECK(!Vfs_Exists(user, "YUME.CFG"));
    Vfs_Destroy(user);
    Vfs_Destroy(original);
    return result;
}

TEST(original_options_import_without_copying_dos_process_bytes)
{
    FIXTURE fixture = M_Open();
    for (uint8_t music = 0; music <= 2; music++) {
        for (uint8_t keys = 0; keys <= 2; keys++) {
            for (uint8_t difficulty = 0; difficulty <= 3; difficulty++) {
                const uint8_t bytes[] = {
                    music, keys, difficulty, 0xaa, 0xff, 0xff, 0xff, 0xff,
                };
                M_Write(fixture.original, "YUME.CFG", bytes, sizeof(bytes));
                SETTINGS settings = {};
                CHECK(Result_Ignore(M_Import(&fixture, &settings)));
                CHECK_EQ_INT(settings.music, music);
                CHECK_EQ_INT(settings.keys, keys);
                CHECK_EQ_INT(settings.difficulty, difficulty);
                char *const path = TestDir_Join(fixture.original, "YUME.CFG");
                char *const saved = TestDir_Read(path);
                CHECK(saved != nullptr);
                CHECK(memcmp(saved, bytes, sizeof(bytes)) == 0);
                Mem_Free(saved);
                Mem_Free(path);
            }
        }
    }
    M_Close(&fixture);
}

TEST(native_configuration_blocks_reimport_even_when_empty)
{
    FIXTURE fixture = M_Open();
    const uint8_t bytes[] = { 2, 2, 3, 0, 0, 0, 0, 0 };
    M_Write(fixture.original, "YUME.CFG", bytes, sizeof(bytes));
    SETTINGS settings = {};
    CHECK(Result_Ignore(M_Import(&fixture, &settings)));
    CHECK_EQ_INT(settings.difficulty, 3);
    M_Write(fixture.user, "CONFIG.INI", "", 0);
    const SETTINGS expected = { .music = 1, .keys = 0, .difficulty = 1 };
    settings = expected;
    CHECK(Result_Ignore(M_Import(&fixture, &settings)));
    CHECK(memcmp(&settings, &expected, sizeof(settings)) == 0);
    M_Write(fixture.original, "YUME.CFG", bytes, 1);
    CHECK(Result_Ignore(M_Import(&fixture, &settings)));
    CHECK(memcmp(&settings, &expected, sizeof(settings)) == 0);
    M_Close(&fixture);
}

TEST(missing_original_settings_leave_native_values_unchanged)
{
    FIXTURE fixture = M_Open();
    const SETTINGS expected = { .music = 1, .keys = 2, .difficulty = 2 };
    SETTINGS settings = expected;
    CHECK(Result_Ignore(M_Import(&fixture, &settings)));
    CHECK(memcmp(&settings, &expected, sizeof(settings)) == 0);
    M_Close(&fixture);
}

TEST(invalid_lengths_and_options_leave_settings_unchanged)
{
    FIXTURE fixture = M_Open();
    uint8_t bytes[] = { 1, 0, 2, 0, 0, 0, 0, 0, 0 };
    const SETTINGS expected = { .music = 1, .keys = 2, .difficulty = 1 };
    SETTINGS settings = expected;
    const size_t lengths[] = { 0, 3, 7, 9 };
    for (size_t i = 0; i < ARRAY_SIZE(lengths); i++) {
        M_Write(fixture.original, "YUME.CFG", bytes, lengths[i]);
        CHECK(!Result_Ignore(M_Import(&fixture, &settings)));
        CHECK(memcmp(&settings, &expected, sizeof(settings)) == 0);
    }
    const uint8_t maxima[] = { 2, 2, 3 };
    for (size_t field = 0; field < ARRAY_SIZE(maxima); field++) {
        const uint8_t saved = bytes[field];
        bytes[field] = maxima[field] + 1;
        M_Write(fixture.original, "YUME.CFG", bytes, 8);
        CHECK(!Result_Ignore(M_Import(&fixture, &settings)));
        CHECK(memcmp(&settings, &expected, sizeof(settings)) == 0);
        bytes[field] = saved;
    }
    M_Close(&fixture);
}

TEST(native_settings_restart_excludes_transient_dos_key_mode)
{
    FIXTURE fixture = M_Open();
    const uint8_t bytes[] = { 1, 2, 3, 0, 0, 0, 0, 0 };
    M_Write(fixture.original, "YUME.CFG", bytes, sizeof(bytes));
    SETTINGS imported = {};
    CHECK(Result_Ignore(M_Import(&fixture, &imported)));
    CHECK_EQ_INT(imported.keys, 2);
    INI *ini;
    CHECK(Result_Ignore(Ini_Parse("", 0, &g_HeapAllocator, &ini)));
    Config_Save(&g_SettingsSchema, ini, &imported);
    CHECK(Ini_Get(ini, "game", "keys") == nullptr);
    char *const path = TestDir_Join(fixture.user, "config.ini");
    CHECK(Result_Ignore(Ini_Save(ini, path)));
    Ini_Free(ini);
    CHECK(Result_Ignore(Ini_Load(path, &g_HeapAllocator, &ini)));
    SETTINGS restarted = {};
    Config_Load(&g_SettingsSchema, ini, &restarted);
    CHECK_EQ_INT(restarted.music, 1);
    CHECK_EQ_INT(restarted.difficulty, 3);
    CHECK_EQ_INT(restarted.keys, 0);
    CHECK(Result_Ignore(M_Import(&fixture, &restarted)));
    CHECK_EQ_INT(restarted.keys, 0);
    Ini_Free(ini);
    Mem_Free(path);
    M_Close(&fixture);
}

TEST(confirmation_debouncing_defaults_on_and_persists_its_native_option)
{
    SETTINGS settings = {};
    Config_SetDefaults(&g_SettingsSchema, &settings);
    CHECK(settings.fix_debouncing);
    settings.fix_debouncing = false;
    INI *ini;
    CHECK(Result_Ignore(Ini_Parse("", 0, &g_HeapAllocator, &ini)));
    Config_Save(&g_SettingsSchema, ini, &settings);
    CHECK_EQ_STR(Ini_Get(ini, "fixes", "debouncing"), "false");
    SETTINGS reloaded = {};
    Config_Load(&g_SettingsSchema, ini, &reloaded);
    CHECK(!reloaded.fix_debouncing);
    Ini_Free(ini);
}

TEST(bold_text_fix_defaults_on_and_persists_its_native_option)
{
    SETTINGS settings = {};
    Config_SetDefaults(&g_SettingsSchema, &settings);
    CHECK(settings.fix_bold_text);
    settings.fix_bold_text = false;
    INI *ini;
    CHECK(Result_Ignore(Ini_Parse("", 0, &g_HeapAllocator, &ini)));
    Config_Save(&g_SettingsSchema, ini, &settings);
    CHECK_EQ_STR(Ini_Get(ini, "fixes", "bold_text"), "false");
    SETTINGS reloaded = {};
    Config_Load(&g_SettingsSchema, ini, &reloaded);
    CHECK(!reloaded.fix_bold_text);
    Ini_Free(ini);
}

TEST(original_import_preserves_native_fixes_on_success_and_failure)
{
    for (size_t fix = 0; fix < 2; fix++) {
        FIXTURE fixture = M_Open();
        uint8_t bytes[] = { 1, 2, 3, 0, 0, 0, 0, 0 };
        M_Write(fixture.original, "YUME.CFG", bytes, sizeof(bytes));
        SETTINGS settings = { .fix_debouncing = fix != 0 };
        CHECK(Result_Ignore(M_Import(&fixture, &settings)));
        CHECK_EQ_INT(settings.music, 1);
        CHECK_EQ_INT(settings.keys, 2);
        CHECK_EQ_INT(settings.difficulty, 3);
        CHECK_EQ_INT(settings.fix_debouncing, fix != 0);
        bytes[0] = 3;
        M_Write(fixture.original, "YUME.CFG", bytes, sizeof(bytes));
        CHECK(!Result_Ignore(M_Import(&fixture, &settings)));
        CHECK_EQ_INT(settings.music, 1);
        CHECK_EQ_INT(settings.keys, 2);
        CHECK_EQ_INT(settings.difficulty, 3);
        CHECK_EQ_INT(settings.fix_debouncing, fix != 0);
        M_Close(&fixture);
    }
}
