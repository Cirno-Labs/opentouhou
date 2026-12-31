#pragma once

#include "core/config.h"

#include <stdint.h>

// Holds the game settings, kept in the [game] section of config.ini.

typedef enum {
    SETTINGS_MUSIC_OFF = 0,
    SETTINGS_MUSIC_WAVE = 1,
    SETTINGS_MUSIC_MIDI = 2,
} SETTINGS_MUSIC;

typedef enum {
    SETTINGS_COLOR_32 = 0,
    SETTINGS_COLOR_16 = 1,
} SETTINGS_COLOR;

// Names what the stage hints do: every mode but off reads the hint files
// hint/hint_auto.txt and hint/hint_user.txt, and record also writes
// hint_auto.txt when the hints end.
typedef enum {
    SETTINGS_HINTS_OFF = 0,
    SETTINGS_HINTS_ON = 1,
    SETTINGS_HINTS_RECORD = 2,
} SETTINGS_HINTS;

typedef struct {
    int32_t music; // a SETTINGS_MUSIC
    // Reads each music track whole into memory before it plays.
    bool preload_music;
    // A SETTINGS_COLOR: the screen's color depth.
    int32_t color;
    bool sound; // plays sound effects
    // Shows the frame rate.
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
