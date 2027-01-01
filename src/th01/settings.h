#pragma once

#include "core/config.h"
#include "core/io/reader.h"
#include "core/vfs/types.h"

typedef enum {
    DIFFICULTY_EASY,
    DIFFICULTY_NORMAL,
    DIFFICULTY_HARD,
    DIFFICULTY_LUNATIC,
} DIFFICULTY;

typedef enum {
    SETTINGS_MUSIC_OFF,
    SETTINGS_MUSIC_FM,
    // Plays a mod's midi/<song>.mid in place of the FM song; only
    // config.ini sets it.
    SETTINGS_MUSIC_MIDI,
} SETTINGS_MUSIC;

typedef struct {
    int32_t difficulty;
    int32_t music;
    int32_t bombs;
    // Extra lives: the menu shows this + 3; remaining lives start at this + 2.
    int32_t lives_extra;
    // Acts once per confirm press where the original acts on a held key.
    bool fix_debouncing;
    // Draws bold half- and full-width text without the original's lost dots.
    bool fix_bold_text;
} SETTINGS;

// Holds the game options and optional fixes, kept in the [game] and [fixes]
// sections of the user directory's config.ini.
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

// Imports REIIDEN.CFG when user_files has no config.ini, even an empty one.
RESULT Settings_ImportOriginal(
    VFS *files, const VFS *user_files, SETTINGS *settings);
