#pragma once

// Owns battle pause release gates and CPU-only quit fading. The battle
// resumes its interrupted iteration after either RESUME or QUIT.

#include "th03/input.h"
#include "th03/wait.h"

typedef enum {
    PAUSE_WAIT,
    PAUSE_RESUME,
    PAUSE_QUIT,
} PAUSE_RESULT;

typedef struct {
    PAUSE_RESULT result;
    bool sensed;
} PAUSE_EVENTS;

void Pause_Init(void);

// Flushes the pause beep and polls the held keys, or starts the existing
// black fade for CPU/CPU, which reads no keys.
PAUSE_EVENTS Pause_Begin(
    bool both_cpu, const INPUT_FRAME *input, WAIT_CLOCK *clock);

// Steps once per new reference edge. Q wins over cancel at the command
// poll; quitting has no exit beep. Palette fades show without drawing a
// new frame.
PAUSE_EVENTS Pause_Update(const INPUT_FRAME *input);
