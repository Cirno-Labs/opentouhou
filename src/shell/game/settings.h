#pragma once

#include "core/base/result.h"
#include "core/config.h"
#include "core/ini.h"
#include "shell/game/desc.h"

#include <stdint.h>

// Scales the screen to the window: square pixels as large as the window
// allows, a smooth filter, or square pixels at a whole multiple.

typedef enum {
    SHELL_SCALING_SHARP,
    SHELL_SCALING_SMOOTH,
    SHELL_SCALING_INTEGER,
} SHELL_SCALING;

// Holds the shell's own settings, loaded and saved by shell/game.
typedef struct {
    bool fullscreen; // as loaded; shell/game/window holds the live mode
    bool interpolation; // smooths motion between ticks
    int32_t scaling; // a SHELL_SCALING
    int32_t screenshot_resolution;
    int32_t screenshot_format;
    int32_t screenshot_jpeg_quality;
} SHELL_SETTINGS;

extern const CONFIG_SCHEMA g_ShellSettingsSchema;

// Loads config.ini from user_dir, or starts an empty one when user_dir is
// nullptr or the file cannot be read, and loads the shell's settings and
// the game's from it.
RESULT Shell_LoadSettings(const GAME_DESC *desc, const char *user_dir);

// Returns config.ini as Shell_LoadSettings loaded it, for the parts of
// shell/game that keep settings of their own there.
const INI *Shell_GetConfig(void);

// Notes the settings that every part loaded, so that a save can tell which
// ones changed.
RESULT Shell_RecordLoadedSettings(void);

// Returns the shell's settings.
const SHELL_SETTINGS *Shell_GetSettings(void);

// Asks to save current game settings, shell settings and input bindings to
// config.ini after the tick. Merges edits made on disk while the game ran.
// Multiple requests in one tick save once. Reports errors through the log.
void Shell_RequestSaveSettings(void);

// Saves the settings if Shell_RequestSaveSettings asked for it.
void Shell_ApplySaveRequest(void);

// Saves the settings and frees config.ini.
void Shell_CloseSettings(void);
