#include "th11/settings.h"

#define M_BGM_VOLUME 100
#define M_SE_VOLUME 80

static const char *const m_MusicNames[] = { "off", "wave", "midi", nullptr };
static const char *const m_ColorNames[] = { "32", "16", nullptr };
static const char *const m_HintNames[] = { "off", "on", "record", nullptr };

static const CONFIG_OPTION m_Options[] = {
    CONFIG_ENUM(
        SETTINGS, "game", "music", music, SETTINGS_MUSIC_WAVE, m_MusicNames),
    CONFIG_BOOL(SETTINGS, "game", "preload_music", preload_music, false),
    CONFIG_ENUM(
        SETTINGS, "game", "color", color, SETTINGS_COLOR_32, m_ColorNames),
    CONFIG_BOOL(SETTINGS, "game", "sound", sound, true),
    CONFIG_BOOL(SETTINGS, "game", "show_fps", show_fps, true),
    CONFIG_INT(
        SETTINGS, "game", "bgm_volume", bgm_volume, M_BGM_VOLUME, 0, 100),
    CONFIG_INT(SETTINGS, "game", "se_volume", se_volume, M_SE_VOLUME, 0, 100),
    CONFIG_ENUM(
        SETTINGS, "game", "hints", hints, SETTINGS_HINTS_OFF, m_HintNames),
};

static const CONFIG_SCHEMA m_Schema = CONFIG_SCHEMA_OF(SETTINGS, m_Options);

static SETTINGS m_Settings = {
    .music = SETTINGS_MUSIC_WAVE,
    .color = SETTINGS_COLOR_32,
    .sound = true,
    .show_fps = true,
    .bgm_volume = M_BGM_VOLUME,
    .se_volume = M_SE_VOLUME,
    .hints = SETTINGS_HINTS_OFF,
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

void Settings_Load(const INI *const ini)
{
    Config_Load(&m_Schema, ini, &m_Settings);
}

void Settings_Save(INI *const ini)
{
    Config_Save(&m_Schema, ini, &m_Settings);
}
