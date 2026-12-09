#pragma once

// The black-out before the program switches to another binary: the palette
// fades to black over sixteen VSyncs with the VSync counters stopped.

#include "th01/display/colors.h"
#include "th01/wait.h"

typedef struct {
    COLORS_FADE fade;
    VSYNC_WAIT wait;
} BLACK_OUT;

// Starts the fade and masks the VSync counters.
void BlackOut_Begin(BLACK_OUT *black_out);

// Steps the fade at each VSync edge. Returns true after the last step, when
// the switch follows at once.
bool BlackOut_Tick(BLACK_OUT *black_out);
