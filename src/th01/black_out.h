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

// Steps at each VSync edge; true after the last step, when the switch follows.
bool BlackOut_Tick(BLACK_OUT *black_out);
