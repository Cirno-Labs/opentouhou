#pragma once

// Runs the stage start: the stage and boss setup, the entrances and the
// stage title.

#include "th01/input.h"

#include <stdint.h>

typedef enum {
    GAMEPLAY_STAGE_START_WAIT,
    GAMEPLAY_STAGE_START_RUNNING,
    GAMEPLAY_STAGE_START_DONE,
} GAMEPLAY_STAGE_START;

// Enters the stage start at its first step.
void Gameplay_BeginStageStart(void);

// Runs one step of the stage start. WAIT ends the tick; RUNNING and DONE
// let it go on, and DONE means the life begins next.
GAMEPLAY_STAGE_START Gameplay_StepStageStart(
    const INPUT_SAMPLE *raw, uint64_t host_tick);
