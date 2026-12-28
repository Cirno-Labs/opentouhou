#include "th02/settings.h"

#include "core/io/reader.h"

static const char *const m_DifficultyNames[] = {
    "easy", "normal", "hard", "lunatic", nullptr,
};

static const char *const m_MusicNames[] = { "off", "fm", "midi", nullptr };

static const CONFIG_OPTION m_Options[] = {
    CONFIG_ENUM(
        SETTINGS, "game", "difficulty", difficulty, DIFFICULTY_NORMAL,
        m_DifficultyNames),
    CONFIG_ENUM(
        SETTINGS, "game", "music", music, SETTINGS_MUSIC_FM, m_MusicNames),
    CONFIG_INT(SETTINGS, "game", "bombs", bombs, 3, 0, 3),
    CONFIG_INT(SETTINGS, "game", "lives", lives, 2, 0, 4),
    CONFIG_BOOL(SETTINGS, "game", "reduce_effects", reduce_effects, false),
    CONFIG_BOOL(
        SETTINGS, "fixes", "bomb_transition_overread",
        fix_bomb_transition_overread, true),
    CONFIG_BOOL(SETTINGS, "fixes", "bold_text", fix_bold_text, true),
};

const CONFIG_SCHEMA g_SettingsSchema = CONFIG_SCHEMA_OF(SETTINGS, m_Options);

static SETTINGS m_Settings = {
    .difficulty = DIFFICULTY_NORMAL,
    .music = SETTINGS_MUSIC_FM,
    .bombs = 3,
    .lives = 2,
    .fix_bomb_transition_overread = true,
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
    SETTINGS settings;
    Config_SetDefaults(&g_SettingsSchema, &settings);
    settings.difficulty = Reader_ReadI8(reader);
    settings.music = Reader_ReadI8(reader);
    settings.bombs = Reader_ReadI8(reader);
    settings.lives = Reader_ReadI8(reader);
    const uint8_t reduce_effects = Reader_ReadU8(reader);
    Reader_Skip(reader, 3);
    MUST(Reader_Result(reader));
    FAIL_IF(
        settings.difficulty < DIFFICULTY_EASY
            || settings.difficulty > DIFFICULTY_LUNATIC,
        "Invalid huuma.cfg difficulty: %d", settings.difficulty);
    FAIL_IF(
        settings.music < SETTINGS_MUSIC_OFF
            || settings.music > SETTINGS_MUSIC_MIDI,
        "Invalid huuma.cfg music mode: %d", settings.music);
    FAIL_IF(
        settings.bombs < 0 || settings.bombs > 3, "Invalid huuma.cfg bombs: %d",
        settings.bombs);
    FAIL_IF(
        settings.lives < 0 || settings.lives > 4,
        "Invalid huuma.cfg spare lives: %d", settings.lives);
    FAIL_IF(
        reduce_effects > 1, "Invalid huuma.cfg effect flag: %u",
        reduce_effects);
    settings.reduce_effects = reduce_effects != 0;
    *out = settings;
    return OK;
}

RESULT Settings_ImportOriginal(
    VFS *const original_files, const VFS *const user_files,
    SETTINGS *const settings)
{
    if (Vfs_Exists(user_files, "config.ini")
        || !Vfs_Exists(original_files, "huuma.cfg")) {
        return OK;
    }
    READER reader;
    MUST(Vfs_Open(original_files, "huuma.cfg", VFS_STREAM, &reader));
    const RESULT result = M_ReadSettings(&reader, settings);
    Reader_Close(&reader);
    return result;
}
