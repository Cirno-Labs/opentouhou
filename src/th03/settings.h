#pragma once

// The game's options as config.ini holds them, and the DOS key mode,
// which config.ini leaves out. Without config.ini, the original's YUME.CFG
// is imported read-only.

#include "core/config.h"
#include "core/vfs.h"

// Names the difficulties, as difficulty holds them.
typedef enum {
    DIFFICULTY_EASY = 0,
    DIFFICULTY_NORMAL = 1,
    DIFFICULTY_HARD = 2,
    DIFFICULTY_LUNATIC = 3,
    DIFFICULTY_COUNT = 4,
} DIFFICULTY;

typedef struct {
    int32_t music;
    int32_t keys;
    int32_t difficulty;
    bool fix_debouncing;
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

// Imports the original YUME.CFG only when config.ini is absent. A missing
// original file succeeds without changing settings.
RESULT Settings_ImportOriginal(
    VFS *original_files, const VFS *user_files, SETTINGS *settings);
