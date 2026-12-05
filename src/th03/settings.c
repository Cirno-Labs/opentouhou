#include "th03/settings.h"

static const char *const m_MusicNames[] = { "off", "fm", "midi", nullptr };
static const char *const m_RankNames[] = {
    "easy", "normal", "hard", "lunatic", nullptr,
};

static const CONFIG_OPTION m_Options[] = {
    CONFIG_ENUM(SETTINGS, "game", "music", music, 1, m_MusicNames),
    CONFIG_ENUM(SETTINGS, "game", "rank", rank, 0, m_RankNames),
    CONFIG_BOOL(SETTINGS, "fixes", "debouncing", fix_debouncing, true),
};

SETTINGS g_Settings = { .music = 1, .fix_debouncing = true };
const CONFIG_SCHEMA g_SettingsSchema = CONFIG_SCHEMA_OF(SETTINGS, m_Options);

void Settings_Load(const INI *const ini)
{
    Config_Load(&g_SettingsSchema, ini, &g_Settings);
}

void Settings_Save(INI *const ini)
{
    Config_Save(&g_SettingsSchema, ini, &g_Settings);
}
