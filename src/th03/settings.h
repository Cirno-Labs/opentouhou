#pragma once

// Holds the game options stored in config.ini: BGM mode, key mode and rank.

#include "core/config.h"

typedef struct {
    int32_t music;
    int32_t keys;
    int32_t rank;
} SETTINGS;

extern SETTINGS g_Settings;
extern const CONFIG_SCHEMA g_SettingsSchema;
