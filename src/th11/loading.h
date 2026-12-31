#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Loads the animations that the whole program uses and shows the loading
// screen: sig.anm's sprite and the loading text of ascii.anm.

typedef struct {
    // Counts the draws since the loading screen began. The title waits
    // for 180.
    int32_t frames;
    // Tells whether the calc element ran, which lets the ascii elements
    // run.
    bool done;
} LOADING;

extern const LOADING *const g_Loading;

// Loads sig.anm, the ascii files (ascii.h), text.anm, front.anm and
// bullet.anm, then adds the calc element (priority 3) and the draw
// element (priority 53).
RESULT Loading_Register(void);

// Removes the elements and frees the animations they loaded.
void Loading_Remove(void);

// Starts the loading text of ascii.anm where the loading screen shows it,
// unless it runs already.
void Loading_StartSprite(void);
