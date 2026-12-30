#pragma once

#include "core/config.h"

#include <stdint.h>

// Owns the game preferences stored in the [game] section of config.ini.
// Provides their defaults, current values and INI conversion.

typedef enum {
    SETTINGS_MUSIC_OFF = 0,
    SETTINGS_MUSIC_WAVE = 1,
    SETTINGS_MUSIC_MIDI = 2,
} SETTINGS_MUSIC;

typedef enum {
    SETTINGS_COLOR_32 = 0,
    SETTINGS_COLOR_16 = 1,
} SETTINGS_COLOR;

// Names the stored hint preference.
typedef enum {
    SETTINGS_HINTS_OFF = 0,
    SETTINGS_HINTS_ON = 1,
    SETTINGS_HINTS_RECORD = 2,
} SETTINGS_HINTS;

typedef struct {
    int32_t music; // a SETTINGS_MUSIC
    // Preloads each selected music track into memory before playback.
    bool preload_music;
    // A SETTINGS_COLOR.
    int32_t color;
    bool sound; // the sound effect preference
    // The frame rate display preference.
    bool show_fps;
    // The music and sound effect volumes in percent, from 0 to 100.
    int32_t bgm_volume;
    int32_t se_volume;
    int32_t hints; // a SETTINGS_HINTS
} SETTINGS;

extern const SETTINGS *const g_Settings;

// Puts the defaults in place.
void Settings_Reset(void);

// Replaces every setting.
void Settings_Set(const SETTINGS *settings);

// Loads the settings from config.ini, as Config_Load does.
void Settings_Load(const INI *ini);

// Saves the settings to config.ini.
void Settings_Save(INI *ini);
