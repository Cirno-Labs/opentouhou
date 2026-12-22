#pragma once

#include "core/base/result.h"
#include "core/config.h"
#include "core/host/sdl/run.h"
#include "core/ini.h"

#include <stdint.h>

// Scales the screen to the window: square pixels as large as the window
// allows, a smooth filter, or square pixels at a whole multiple.

typedef enum {
    SDL_HOST_SCALING_SHARP,
    SDL_HOST_SCALING_SMOOTH,
    SDL_HOST_SCALING_INTEGER,
} SDL_HOST_SCALING;

// Holds the host's own settings, loaded and saved by the SDL host.
typedef struct {
    bool fullscreen; // as loaded; core/host/sdl/window holds the live mode
    bool interpolation; // smooths motion between ticks
    int32_t scaling; // a SDL_HOST_SCALING
    int32_t screenshot_resolution;
    int32_t screenshot_format;
    int32_t screenshot_jpeg_quality;
} SDL_HOST_SETTINGS;

extern const CONFIG_SCHEMA g_SdlHostSettingsSchema;

// Loads config.ini from user_dir, or starts an empty one when user_dir is
// nullptr or the file cannot be read, and loads the host's settings and
// the game's from it.
RESULT SdlHost_LoadSettings(const GAME_DESC *desc, const char *user_dir);

// Returns config.ini as SdlHost_LoadSettings loaded it, for the parts of
// the SDL host that keep settings of their own there.
const INI *SdlHost_GetConfig(void);

// Notes the settings that every part loaded, so that a save can tell which
// ones changed.
RESULT SdlHost_RecordLoadedSettings(void);

// Returns the host's settings.
const SDL_HOST_SETTINGS *SdlHost_GetSettings(void);

// Steps the scaling from sharp to smooth to integer and back to sharp,
// and asks to save it, as the scaling hotkey does.
void SdlHost_CycleScaling(void);

// Turns interpolation on or off and asks to save it, as the interpolation
// hotkey does.
void SdlHost_ToggleInterpolation(void);

// Asks to save current game settings, host settings and input bindings to
// config.ini after the tick. Merges edits made on disk while the game ran.
// Multiple requests in one tick save once. Reports errors through the log.
void SdlHost_RequestSaveSettings(void);

// Saves the settings if SdlHost_RequestSaveSettings asked for it.
void SdlHost_ApplySaveRequest(void);

// Saves the settings and frees config.ini.
void SdlHost_FreeSettings(void);
