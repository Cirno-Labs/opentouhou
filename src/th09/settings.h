#pragma once

#include "core/config.h"

#include <stdint.h>

// Holds the game settings, kept in the [game] section of config.ini. The
// title's option menu changes them during a tick, as the original changes
// its configuration.

typedef enum {
    SETTINGS_MUSIC_OFF = 0,
    SETTINGS_MUSIC_WAVE = 1,
    // Plays the wave files: MIDI music is not ported.
    SETTINGS_MUSIC_MIDI = 2,
} SETTINGS_MUSIC;

typedef enum {
    SETTINGS_COLOR_32 = 0,
    SETTINGS_COLOR_16 = 1,
} SETTINGS_COLOR;

// Names the device that a side's input comes from, as the key config lists
// them: a pad, or the whole keyboard or one half of it.
typedef enum {
    SETTINGS_DEVICE_PAD1 = 0,
    SETTINGS_DEVICE_PAD2 = 1,
    SETTINGS_DEVICE_KEYBOARD = 2,
    SETTINGS_DEVICE_KEYBOARD_LEFT = 3,
    SETTINGS_DEVICE_KEYBOARD_RIGHT = 4,
    SETTINGS_DEVICE_COUNT = 5,
} SETTINGS_DEVICE;

// Names what a side's focus button does: move slowly, or charge.
typedef enum {
    SETTINGS_CHARGE_SLOW = 0,
    SETTINGS_CHARGE_CHARGE = 1,
} SETTINGS_CHARGE;

typedef struct {
    // The difficulty that the difficulty select starts on, from 0 to 4:
    // Easy to Lunatic, then Extra.
    int32_t difficulty;
    int32_t music; // a SETTINGS_MUSIC
    // A SETTINGS_COLOR: the screen's color depth. It applies in both window
    // modes; the original's applies in fullscreen only.
    int32_t color;
    bool sound; // plays sound effects
    // Shows the frame rate.
    bool show_fps;
    // The music and sound effect volumes in percent, from 0 to 100.
    int32_t bgm_volume;
    int32_t se_volume;
    // The options' first choice, from 0 to 2: a continue of the story gives
    // this many lives and two more.
    int32_t lives;
    // By side, P1 and P2: a SETTINGS_DEVICE and a SETTINGS_CHARGE.
    int32_t devices[2];
    int32_t charges[2];
} SETTINGS;

extern const SETTINGS *const g_Settings;

// Puts the defaults in place.
void Settings_Reset(void);

// Replaces every setting.
void Settings_Set(const SETTINGS *settings);

// Sets the difficulty that the difficulty select starts on.
void Settings_SetDifficulty(int32_t difficulty);

// Loads the settings from config.ini, as Config_Load does. The window mode
// and pad buttons are the host's [video] fullscreen and [input] bindings;
// pad axis thresholds are core's. The configuration tool's frame skip and
// option flags are not ported.
void Settings_Load(const INI *ini);

// Saves the settings to config.ini.
void Settings_Save(INI *ini);
