#pragma once

#include "core/config.h"
#include "core/vfs.h"

typedef struct {
    int32_t rank;
    int32_t lives;
    int32_t bombs;
    int32_t bgm;
    int32_t sound_effects;
    bool turbo;
    bool setup_complete;
    // Draws bold half-width text without the original's stray dots.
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

// Imports MIKO.CFG into settings only while native config.ini is absent.
// Keeps rank FF as pending setup with typed rank 1. A missing or short
// record, a wrong checksum or an option out of range gives the original
// factory options and requests setup, as ZUN.COM recreates the file then.
// Ignores DOS process metadata and trailing bytes. I/O failure leaves
// settings unchanged. Writes no files.
RESULT Settings_ImportOriginal(
    VFS *original_files, const VFS *user_files, SETTINGS *settings);
