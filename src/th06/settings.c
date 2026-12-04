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

const CONFIG_SCHEMA g_SettingsSchema = CONFIG_SCHEMA_OF(SETTINGS, m_Options);

SETTINGS g_Settings = {
    .lives = M_LIVES,
    .bombs = M_BOMBS,
    .difficulty = M_DIFFICULTY,
    .music = SETTINGS_MUSIC_WAVE,
    .color = SETTINGS_COLOR_32,
    .sound = true,
    .show_fps = true,
};
