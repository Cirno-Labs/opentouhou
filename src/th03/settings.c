#include "th03/settings.h"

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
