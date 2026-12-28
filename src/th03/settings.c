#include "th03/settings.h"

#include "core/io/reader.h"

static const char *const m_MusicNames[] = { "off", "fm", "midi", nullptr };
static const char *const m_DifficultyNames[] = {
    "easy", "normal", "hard", "lunatic", nullptr,
};

static const CONFIG_OPTION m_Options[] = {
    CONFIG_ENUM(SETTINGS, "game", "music", music, 1, m_MusicNames),
    CONFIG_ENUM(SETTINGS, "game", "rank", difficulty, 0, m_DifficultyNames),
    CONFIG_BOOL(SETTINGS, "fixes", "debouncing", fix_debouncing, true),
    CONFIG_BOOL(SETTINGS, "fixes", "bold_text", fix_bold_text, true),
};

const CONFIG_SCHEMA g_SettingsSchema = CONFIG_SCHEMA_OF(SETTINGS, m_Options);

static SETTINGS m_Settings = {
    .music = 1,
    .fix_debouncing = true,
    .fix_bold_text = true,
};

const SETTINGS *const g_Settings = &m_Settings;

void Settings_Reset(void)
{
    Config_SetDefaults(&g_SettingsSchema, &m_Settings);
}

void Settings_Set(const SETTINGS *const settings)
{
    m_Settings = *settings;
}

void Settings_Load(const INI *const ini)
{
    Config_Load(&g_SettingsSchema, ini, &m_Settings);
}

void Settings_Save(INI *const ini)
{
    Config_Save(&g_SettingsSchema, ini, &m_Settings);
}

static RESULT M_ReadSettings(READER *const reader, SETTINGS *const out)
{
    FAIL_IF(Reader_Remaining(reader) != 8, "Invalid YUME.CFG size");
    SETTINGS settings = *out;
    settings.music = Reader_ReadU8(reader);
    settings.keys = Reader_ReadU8(reader);
    settings.difficulty = Reader_ReadU8(reader);
    Reader_Skip(reader, 5);
    MUST(Reader_Result(reader));
    FAIL_IF(settings.music > 2, "Invalid YUME.CFG music mode");
    FAIL_IF(settings.keys > 2, "Invalid YUME.CFG key mode");
    FAIL_IF(settings.difficulty > DIFFICULTY_LUNATIC, "Invalid YUME.CFG rank");
    *out = settings;
    return OK;
}

RESULT Settings_ImportOriginal(
    VFS *const original_files, const VFS *const user_files,
    SETTINGS *const settings)
{
    if (Vfs_Exists(user_files, "config.ini")
        || !Vfs_Exists(original_files, "yume.cfg")) {
        return OK;
    }
    READER reader;
    MUST(Vfs_Open(original_files, "yume.cfg", VFS_STREAM, &reader));
    const RESULT result = M_ReadSettings(&reader, settings);
    Reader_Close(&reader);
    return result;
}
