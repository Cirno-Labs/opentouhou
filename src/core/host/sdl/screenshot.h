#pragma once

#include "core/base/result.h"
#include "core/host/sdl/settings.h"

// Saves the last rendered frame to the user's screenshots, named and
// scaled per the settings the host's hotkey triggers this with.

RESULT SdlHost_SaveScreenshot(
    const char *user_dir, const char *game_id,
    const SDL_HOST_SETTINGS *settings);
