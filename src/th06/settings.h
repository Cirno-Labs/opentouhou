#pragma once

#include "core/config.h"

#include <stdint.h>

// Holds the settings of the original's 東方紅魔郷.cfg that change what the
// port does. the SDL host keeps them in the [game] section of config.ini. The
// title's option menu changes them during a tick, as the original changes
// its configuration.
//
// These settings of the original are not ported:
// - the frame skip, MIDI music (MIDI plays the wave files), and the
//   option flags of the original's configuration tool: color add
//   emulation, vertex buffers, 16-bit textures, back buffer clears, frame
//   items, Gouraud shading, depth tests, the 60-frame mode, color
//   blending, the reference rasterizer, fog and DirectInput;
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
    // The difficulty that the difficulty select starts on, from 0 to 4.
    int32_t difficulty;
    int32_t music; // a SETTINGS_MUSIC
    // A SETTINGS_COLOR: the screen's color depth. It applies in both window
    // modes; the original's applies in fullscreen only.
    int32_t color;
    // Plays sound effects, and music unless music is SETTINGS_MUSIC_OFF.
    bool sound;
    // Shows the frame rate outside ending scenes.
    bool show_fps;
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
