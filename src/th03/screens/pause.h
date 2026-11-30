#pragma once

// Owns battle pause release gates and CPU-only quit fading. The battle
// resumes its interrupted iteration after either RESUME or QUIT.

#include <stdint.h>

typedef enum {
    PAUSE_WAIT,
    PAUSE_RESUME,
    PAUSE_QUIT,
} PAUSE_RESULT;

void Pause_Init(void);

// Flushes the pause beep, or starts the existing black fade for CPU/CPU.
void Pause_Begin(bool both_cpu);

// Runs once per reference edge. Q wins over cancel at the command poll;
// quitting has no exit beep. Palette fades show without drawing a new frame.
PAUSE_RESULT Pause_Update(uint16_t keys);
