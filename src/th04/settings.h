#pragma once

#include "core/config.h"

typedef struct {
    int32_t rank;
    int32_t lives;
    int32_t bombs;
    int32_t bgm;
    int32_t sound_effects;
    bool turbo;
} SETTINGS;

extern SETTINGS g_Settings;
extern const CONFIG_SCHEMA g_SettingsSchema;

// Loads the settings from config.ini, as Config_Load does.
void Settings_Load(const INI *ini);

// Saves the settings to config.ini.
void Settings_Save(INI *ini);
