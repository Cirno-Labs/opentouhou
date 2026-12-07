#pragma once

#include "core/config.h"

#include <stdint.h>

// Holds the game settings and optional fixes. the SDL host keeps them in
// the [game] and [fixes] sections of config.ini. The
// title's option menu changes them during a tick, as the original changes
// its configuration.
//
// These settings of the original are not ported:
// - the frame skip, MIDI music (MIDI plays the wave files), and the
//   option flags of the original's configuration tool;
// - the pad axis thresholds, which core's [input] settings own.
//
// The window mode and the pad button mapping are the host's [video]
// fullscreen and [input] bindings. The title's options change them through
// the SDL host.

typedef enum {
    SETTINGS_MUSIC_OFF = 0,
    SETTINGS_MUSIC_WAVE = 1,
    SETTINGS_MUSIC_MIDI = 2,
} SETTINGS_MUSIC;

typedef enum {
    SETTINGS_COLOR_32 = 0,
    SETTINGS_COLOR_16 = 1,
} SETTINGS_COLOR;

typedef struct {
    int32_t lives; // the lives a game starts with, from 0 to 4
    int32_t bombs; // the bombs a game starts with, from 0 to 3
    // The difficulty that the difficulty select starts on, from 0 to 5: 4
    // is Extra and 5 Phantasm.
    int32_t difficulty;
    int32_t music; // a SETTINGS_MUSIC
    // A SETTINGS_COLOR: the screen's color depth. It applies in both window
    // modes; the original's applies in fullscreen only.
    int32_t color;
    bool sound; // plays sound effects
    // Shows the frame rate outside ending scenes.
    bool show_fps;
    // Focuses while a pad holds shoot.
    bool shoot_focuses;
    // Slows the game down where many bullets show. Such a game saves no
    // score and no replay.
    bool slowdown;
    // How many visual effects draw, from 0 to 2.
    int32_t effects_quality;
    // Prevents replay score corruption and false shoot presses on resume.
    bool fix_replay_desync;
    // Has gameplay act on the buttons of the calc that reads them, a calc
    // sooner, as VsyncPatch makes the original do.
    bool fix_input_lag;
} SETTINGS;

extern const SETTINGS *const g_Settings;

// Puts the defaults in place.
void Settings_Reset(void);

// Replaces every setting.
void Settings_Set(const SETTINGS *settings);

// Sets the difficulty that the difficulty select starts on.
void Settings_SetDifficulty(int32_t difficulty);

// Loads the settings from config.ini, as Config_Load does.
void Settings_Load(const INI *ini);

// Saves the settings to config.ini.
void Settings_Save(INI *ini);
