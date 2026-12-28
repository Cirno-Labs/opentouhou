#pragma once

// A fake th03/input.c: g_Input reads fake_Input, and Input_Keep and
// Input_KeepMerged both log as Input_Keep and copy what they keep into
// fake_Kept, which g_InputKept reads; g_InputSamples reads fake_Samples.

#include "th03/input.h"

typedef struct {
    INPUT_FRAME frame;
    bool interface_input;
} FAKE_KEPT;

extern INPUT_FRAME fake_Input;
extern FAKE_KEPT fake_Kept;
extern INPUT_SAMPLE fake_Samples[2];
