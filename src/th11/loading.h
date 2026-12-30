#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Loads the shared animation resources and shows the loading sprites.
// Owns their lifetime and the loading screen's update and draw callbacks.

typedef struct {
    int32_t frames;
    bool done;
} LOADING;

extern const LOADING *const g_Loading;

// Loads sig, ASCII, text, front and bullet animations, then registers
// calc3 and draw53. The first calc activates ASCII and marks loading done.
RESULT Loading_Register(void);

// Removes the callbacks and releases their animation resources.
void Loading_Remove(void);
