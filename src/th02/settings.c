#include "th02/settings.h"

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
