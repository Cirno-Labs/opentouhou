#include "th04/settings.h"

static const char *const m_Ranks[] = {
    "easy", "normal", "hard", "lunatic", nullptr,
};

static const char *const m_Music[] = { "off", "fm26", "fm86", nullptr };

static const char *const m_Effects[] = { "off", "fm", "beep", nullptr };

static const CONFIG_OPTION m_Options[] = {
    CONFIG_ENUM(SETTINGS, "game", "rank", rank, 1, m_Ranks),
    CONFIG_INT(SETTINGS, "game", "lives", lives, 3, 1, 6),
    CONFIG_INT(SETTINGS, "game", "bombs", bombs, 2, 0, 2),
    CONFIG_ENUM(SETTINGS, "game", "music", bgm, 2, m_Music),
    CONFIG_ENUM(SETTINGS, "game", "sound_effects", sound_effects, 1, m_Effects),
    CONFIG_BOOL(SETTINGS, "game", "turbo", turbo, true),
};

SETTINGS g_Settings = {
    .rank = 1,
    .lives = 3,
    .bombs = 2,
    .bgm = 2,
    .sound_effects = 1,
    .turbo = true,
};

const CONFIG_SCHEMA g_SettingsSchema = CONFIG_SCHEMA_OF(SETTINGS, m_Options);

void Settings_Load(const INI *const ini)
{
    Config_Load(&g_SettingsSchema, ini, &g_Settings);
}

void Settings_Save(INI *const ini)
{
    Config_Save(&g_SettingsSchema, ini, &g_Settings);
}
