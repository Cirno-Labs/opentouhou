#pragma once

// The game's options as config.ini holds them. Without config.ini, the
// original's eight-byte huuma.cfg is imported read-only.

#include "core/config.h"
#include "core/vfs.h"

typedef enum {
    DIFFICULTY_EASY,
    DIFFICULTY_NORMAL,
    DIFFICULTY_HARD,
    DIFFICULTY_LUNATIC,
} DIFFICULTY;

typedef enum {
    SETTINGS_MUSIC_OFF,
    SETTINGS_MUSIC_FM,
    SETTINGS_MUSIC_MIDI,
} SETTINGS_MUSIC;

typedef struct {
    int32_t difficulty;
    int32_t music;
    int32_t bombs;
    // Spare lives; the game shows lives + 1.
    int32_t lives;
    bool reduce_effects;
    bool fix_bomb_transition_overread;
    // Draws bold half- and full-width text without the original's lost dots.
    bool fix_bold_text;
} SETTINGS;

extern const SETTINGS *const g_Settings;
extern const CONFIG_SCHEMA g_SettingsSchema;

// Puts the defaults in place.
void Settings_Reset(void);

// Replaces every setting.
void Settings_Set(const SETTINGS *settings);

// Loads the settings from config.ini, as Config_Load does.
void Settings_Load(const INI *ini);

// Saves the settings to config.ini.
void Settings_Save(INI *ini);

// Imports huuma.cfg read-only unless config.ini exists, even an empty one.
RESULT Settings_ImportOriginal(
    VFS *original_files, const VFS *user_files, SETTINGS *settings);
