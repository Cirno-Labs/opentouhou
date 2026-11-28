#include "th02/settings.h"

static const char *const m_DifficultyNames[] = {
    "easy", "normal", "hard", "lunatic", nullptr,
};
static const char *const m_MusicNames[] = { "off", "fm", "midi", nullptr };

static const CONFIG_OPTION m_Options[] = {
    CONFIG_ENUM(
        TH02_SETTINGS, "game", "difficulty", difficulty, TH02_DIFFICULTY_NORMAL,
        m_DifficultyNames),
    CONFIG_ENUM(
        TH02_SETTINGS, "game", "music", music, TH02_MUSIC_FM, m_MusicNames),
    CONFIG_INT(TH02_SETTINGS, "game", "bombs", bombs, 3, 0, 3),
    CONFIG_INT(TH02_SETTINGS, "game", "lives", lives, 2, 0, 4),
    CONFIG_BOOL(TH02_SETTINGS, "game", "reduce_effects", reduce_effects, false),
    CONFIG_BOOL(
        TH02_SETTINGS, "fixes", "bomb_transition_overread",
        fix_bomb_transition_overread, true),
};

const CONFIG_SCHEMA g_Th02SettingsSchema =
    CONFIG_SCHEMA_OF(TH02_SETTINGS, m_Options);

TH02_SETTINGS g_Th02Settings = {
    .difficulty = TH02_DIFFICULTY_NORMAL,
    .music = TH02_MUSIC_FM,
    .bombs = 3,
    .lives = 2,
    .fix_bomb_transition_overread = true,
};
