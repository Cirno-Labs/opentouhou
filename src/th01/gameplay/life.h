#pragma once

// Runs the lives of a stage: the stage start, the wait for the first
// shot, play, misses, the victory and the fade out before each scene
// switch; pushes pause, bonus and Game Over over gameplay.

#include "th01/input.h"

#include <stdint.h>

// Enters the stage start, which the life steps run before the life begins.
void Gameplay_BeginStage(void);

// Enters the life at its first step.
void Gameplay_BeginLife(void);

// Runs one step of the life and returns whether the tick goes on.
bool Gameplay_StepLife(const INPUT_SAMPLE *raw, uint64_t host_tick);

// Fades out and begins gameplay again with a new credit.
void Gameplay_Continue(void);

// Fades out and returns to the title.
void Gameplay_Quit(void);
