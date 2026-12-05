#pragma once

// Runs the stage start: the stage and boss setup, the entrances and the
// stage title.

#include "th01/input.h"

#include <stdint.h>

// Enters the stage start at its first step.
void Gameplay_BeginStageStart(void);

// Runs one step of the stage start and returns whether the tick goes on.
bool Gameplay_StepStageStart(const INPUT_SAMPLE *raw, uint64_t host_tick);
