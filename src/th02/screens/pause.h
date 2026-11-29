#pragma once

// The pause menu entered from gameplay: Resume or Quit, with a
// confirmation prompt on Quit.

#include "th02/assets/scripts.h"
#include "th02/display/palette.h"
#include "th02/input.h"

typedef enum {
    PAUSE_INPUT,
    PAUSE_FRAME,
    PAUSE_RESUME,
    PAUSE_QUIT,
} PAUSE_RESULT;

typedef struct {
    PAUSE_RESULT result;
    uint16_t keys;
} PAUSE_EVENTS;

// Clears the pause state, once per MAIN run.
void Pause_Init(void);

// Opens the pause menu, keeping the selection and color bytes; null assets
// draw nothing.
void Pause_Begin(const PAUSE_ASSETS *assets, uint16_t keys);

// Runs one frame for keys, read only after INPUT; confirmation wins over
// cancel.
PAUSE_EVENTS Pause_Update(uint16_t keys);
