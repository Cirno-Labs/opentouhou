#include "th06/settings.h"

#define M_LIVES 2
#define M_BOMBS 3
#define M_DIFFICULTY 1

static const char *const m_MusicNames[] = { "off", "wave", "midi", nullptr };
static const char *const m_ColorNames[] = { "32", "16", nullptr };

static const CONFIG_OPTION m_Options[] = {
    CONFIG_INT(SETTINGS, "game", "lives", lives, M_LIVES, 0, 4),
    CONFIG_INT(SETTINGS, "game", "bombs", bombs, M_BOMBS, 0, 3),
    CONFIG_INT(SETTINGS, "game", "difficulty", difficulty, M_DIFFICULTY, 0, 4),
    CONFIG_ENUM(
        SETTINGS, "game", "music", music, SETTINGS_MUSIC_WAVE, m_MusicNames),
    CONFIG_ENUM(
        SETTINGS, "game", "color", color, SETTINGS_COLOR_32, m_ColorNames),
    CONFIG_BOOL(SETTINGS, "game", "sound", sound, true),
    CONFIG_BOOL(SETTINGS, "game", "show_fps", show_fps, true),
};

static const CONFIG_SCHEMA m_Schema = CONFIG_SCHEMA_OF(SETTINGS, m_Options);

static SETTINGS m_Settings = {
    .lives = M_LIVES,
    .bombs = M_BOMBS,
    .difficulty = M_DIFFICULTY,
    .music = SETTINGS_MUSIC_WAVE,
    .color = SETTINGS_COLOR_32,
    .sound = true,
    .show_fps = true,
};

const SETTINGS *const g_Settings = &m_Settings;

void Settings_Reset(void)
{
    Config_SetDefaults(&m_Schema, &m_Settings);
}

void Settings_Set(const SETTINGS *const settings)
{
    m_Settings = *settings;
}

void Settings_SetDifficulty(const int32_t difficulty)
{
    m_Settings.difficulty = difficulty;
}

void Settings_Load(const INI *const ini)
{
    Config_Load(&m_Schema, ini, &m_Settings);
}

void Settings_Save(INI *const ini)
{
    Config_Save(&m_Schema, ini, &m_Settings);
}
