#pragma once

// Holds native music/rank options and process-local DOS key-mode metadata.
// Native config excludes key mode; physical bindings belong to core/input.

#include "core/config.h"

typedef struct {
    int32_t music;
    int32_t keys;
    int32_t rank;
    bool fix_debouncing;
} SETTINGS;

extern SETTINGS g_Settings;
extern const CONFIG_SCHEMA g_SettingsSchema;
