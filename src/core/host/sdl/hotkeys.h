#pragma once

#include "core/input.h"

// Holds the host's own hotkey actions, added as a schema to the game's
// input, separate from the game's own bindings.

typedef struct {
    bool screenshot;
    bool fullscreen;
    bool scaling;
    bool interpolation;
} SDL_HOST_HOTKEYS;

extern const INPUT_SCHEMA g_SdlHostHotkeysSchema;
