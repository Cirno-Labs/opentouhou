#pragma once

// The game's options as config.ini holds them. Without config.ini, the
// original's eight-byte huuma.cfg is imported read-only.

#include "core/config.h"

typedef enum {
    SETTINGS_DIFFICULTY_EASY,
    SETTINGS_DIFFICULTY_NORMAL,
    SETTINGS_DIFFICULTY_HARD,
    SETTINGS_DIFFICULTY_LUNATIC,
} SETTINGS_DIFFICULTY;

typedef enum {
    SETTINGS_MUSIC_OFF,
    SETTINGS_MUSIC_FM,
    SETTINGS_MUSIC_MIDI,
} SETTINGS_MUSIC;

typedef struct {
    int32_t difficulty;
    int32_t music;
    int32_t bombs;
    int32_t lives;
    bool reduce_effects;
    bool fix_bomb_transition_overread;
} SETTINGS;

// The config.ini schema; lives holds spare lives, shown as lives + 1.
extern const CONFIG_SCHEMA g_SettingsSchema;
extern SETTINGS g_Settings;
