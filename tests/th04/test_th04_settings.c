#include "tests/test.h"
#include "th04/settings.h"

#include <string.h>

typedef struct {
    VFS_SOURCE base;
    uint8_t bytes[13];
    size_t size;
    bool present;
    bool user;
    bool fail_read;
    bool fail_open;
    unsigned opens;
} CONFIG_SOURCE;

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    const CONFIG_SOURCE *const config = (const CONFIG_SOURCE *)source;
    return config->present
        && strcmp(path, config->user ? "config.ini" : "miko.cfg") == 0;
}

static RESULT M_Read(
    void *const user, const size_t offset, void *const out, const size_t size)
{
    const CONFIG_SOURCE *const config = user;
    FAIL_IF(config->fail_read, "Injected configuration read failure");
    memcpy(out, config->bytes + offset, size);
    return OK;
}

static void M_CloseReader(void *user)
{
}

static const READER_SOURCE_FUNCS m_ReaderFunctions = {
    .read_at = M_Read,
    .close = M_CloseReader,
};

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    CONFIG_SOURCE *const config = (CONFIG_SOURCE *)source;
    config->opens++;
    FAIL_IF(config->fail_open, "Injected configuration open failure");
    Reader_OpenSource(out, &m_ReaderFunctions, config, config->size, path);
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

static VFS *M_Files(CONFIG_SOURCE *const config, const bool user)
{
    config->base.funcs = &m_Functions;
    config->base.name =
        user ? "native configuration" : "original configuration";
    config->user = user;
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &config->base, 0);
    return files;
}

static void M_Checksum(CONFIG_SOURCE *const config)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < 6; i++) {
        sum = (uint8_t)(sum + config->bytes[i]);
    }
    config->bytes[9] = sum;
}

static void M_CheckDefaults(const SETTINGS *const settings)
{
    CHECK_EQ_INT(settings->difficulty, 1);
    CHECK_EQ_INT(settings->lives, 3);
    CHECK_EQ_INT(settings->bombs, 2);
    CHECK_EQ_INT(settings->music, 1);
    CHECK_EQ_INT(settings->sound_effects, 1);
    CHECK(settings->turbo);
    CHECK(!settings->setup_complete);
}

TEST(original_unsigned_option_clamps_cover_every_byte_value)
{
    CONFIG_SOURCE original = { .size = 13, .present = true };
    CONFIG_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    SETTINGS settings = *g_Settings;
    const uint8_t options[] = {
        2, 4, 1, 2, 1, 1, 0xad, 0xde, 0x7f, 0, 0xa5, 0x5a, 0xff,
    };
    for (size_t field = 1; field <= 4; field++) {
        for (unsigned value = 0; value < 256; value++) {
            memcpy(original.bytes, options, sizeof(options));
            original.bytes[field] = (uint8_t)value;
            M_Checksum(&original);
            const CONFIG_SOURCE before = original;
            CHECK(Result_Log(
                Settings_ImportOriginal(data, native, &settings),
                LOG_LEVEL_ERROR));
            CHECK_EQ_INT(settings.difficulty, 2);
            CHECK_EQ_INT(
                settings.lives,
                field == 1 ? value == 0 || value > 6 ? 3 : value : 4);
            CHECK_EQ_INT(
                settings.bombs, field == 2 ? value > 2 ? 2 : value : 1);
            CHECK_EQ_INT(
                settings.music, field == 3 ? value >= 3 ? 0 : value : 2);
            CHECK_EQ_INT(
                settings.sound_effects,
                field == 4 ? value >= 3 ? 0 : value : 1);
            CHECK(settings.turbo);
            CHECK(settings.setup_complete);
            CHECK(
                memcmp(original.bytes, before.bytes, sizeof(original.bytes))
                == 0);
            CHECK(!Vfs_Exists(native, "miko.cfg"));
        }
    }
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(rank_and_turbo_admission_preserve_setup_without_unsafe_menu_values)
{
    CONFIG_SOURCE original = { .size = 10, .present = true };
    CONFIG_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    SETTINGS settings = *g_Settings;
    const uint8_t options[] = {
        1, 3, 2, 2, 2, 0, 0, 0, 0, 0,
    };
    for (size_t field = 0; field <= 5; field += 5) {
        for (unsigned value = 0; value < 256; value++) {
            memcpy(original.bytes, options, sizeof(options));
            original.bytes[field] = (uint8_t)value;
            M_Checksum(&original);
            CHECK(Result_Ignore(
                Settings_ImportOriginal(data, native, &settings)));
            const bool valid =
                field == 0 ? value < 4 || value == 255 : value < 2;
            if (!valid) {
                M_CheckDefaults(&settings);
            } else {
                CHECK_EQ_INT(
                    settings.difficulty,
                    field == 0 && value != 255 ? value : 1);
                CHECK_EQ_INT(settings.music, 2);
                CHECK_EQ_INT(settings.sound_effects, 2);
                CHECK_EQ_INT(settings.turbo, field == 5 && value != 0);
                CHECK_EQ_INT(
                    settings.setup_complete, field != 0 || value != 255);
            }
        }
    }
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(missing_short_and_bad_checksum_request_setup_without_writing_originals)
{
    SETTINGS settings = *g_Settings;
    CONFIG_SOURCE original = {};
    CONFIG_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    CHECK(Result_Ignore(Settings_ImportOriginal(data, native, &settings)));
    M_CheckDefaults(&settings);
    original.present = true;
    for (size_t size = 0; size < 10; size++) {
        original.size = size;
        CHECK(Result_Ignore(Settings_ImportOriginal(data, native, &settings)));
        M_CheckDefaults(&settings);
    }
    original.size = 10;
    original.bytes[9] = 1;
    CHECK(Result_Ignore(Settings_ImportOriginal(data, native, &settings)));
    M_CheckDefaults(&settings);
    CHECK_EQ_INT(original.bytes[9], 1);
    CHECK(!Vfs_Exists(native, "config.ini"));
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(empty_native_config_blocks_import_and_io_failures_leave_settings_unchanged)
{
    CONFIG_SOURCE original = { .size = 10, .present = true, .fail_open = true };
    CONFIG_SOURCE user = { .present = true };
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    const SETTINGS saved = {
        .difficulty = 3,
        .lives = 6,
        .bombs = 0,
        .music = 0,
        .sound_effects = 2,
        .turbo = false,
        .setup_complete = true,
    };
    SETTINGS settings = saved;
    uint8_t before[sizeof(settings)];
    memcpy(before, &settings, sizeof(before));
    CHECK(Result_Ignore(Settings_ImportOriginal(data, native, &settings)));
    CHECK(memcmp(&settings, before, sizeof(before)) == 0);
    CHECK_EQ_INT(original.opens, 0);
    user.present = false;
    CHECK(!Result_Ignore(Settings_ImportOriginal(data, native, &settings)));
    CHECK(memcmp(&settings, before, sizeof(before)) == 0);
    original.fail_open = false;
    original.fail_read = true;
    CHECK(!Result_Ignore(Settings_ImportOriginal(data, native, &settings)));
    CHECK(memcmp(&settings, before, sizeof(before)) == 0);
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(pending_setup_survives_native_configuration_save_and_reload)
{
    CONFIG_SOURCE original = { .size = 10, .present = true };
    CONFIG_SOURCE user = {};
    const uint8_t bytes[] = {
        255, 3, 2, 1, 1, 1, 0x34, 0x12, 0xff, 0,
    };
    memcpy(original.bytes, bytes, sizeof(bytes));
    M_Checksum(&original);
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    SETTINGS settings = *g_Settings;
    CHECK(Result_Ignore(Settings_ImportOriginal(data, native, &settings)));
    INI *ini = nullptr;
    CHECK(Result_Ignore(Ini_Parse("", 0, &g_HeapAllocator, &ini)));
    Config_Save(&g_SettingsSchema, ini, &settings);
    SETTINGS restored = {};
    Config_Load(&g_SettingsSchema, ini, &restored);
    CHECK_EQ_INT(restored.difficulty, 1);
    CHECK(!restored.setup_complete);
    restored.setup_complete = true;
    Config_Save(&g_SettingsSchema, ini, &restored);
    Config_Load(&g_SettingsSchema, ini, &restored);
    CHECK(restored.setup_complete);
    Ini_Free(ini);
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(bold_text_fix_is_on_by_default_and_survives_the_import)
{
    INI *ini = nullptr;
    CHECK(Result_Ignore(Ini_Parse("", 0, &g_HeapAllocator, &ini)));
    SETTINGS loaded = {};
    Config_Load(&g_SettingsSchema, ini, &loaded);
    CHECK(loaded.fix_bold_text);
    Ini_Free(ini);
    CONFIG_SOURCE original = {};
    CONFIG_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    SETTINGS settings = *g_Settings;
    for (int fix = 0; fix < 2; fix++) {
        settings.fix_bold_text = fix != 0;
        CHECK(Result_Ignore(Settings_ImportOriginal(data, native, &settings)));
        CHECK_EQ_INT(settings.fix_bold_text, fix != 0);
    }
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}
