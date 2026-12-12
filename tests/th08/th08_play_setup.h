#pragma once

#include <stdint.h>

// Runs th08's scene flow from gameplay over the fakes of the stage's
// modules, without data files. Gameplay begins on the first tick.

// Resets the session and the progress and starts the flow at gameplay.
// Set the session up for the run before the first tick.
void Th08Play_SetUp(void);

void Th08Play_TearDown(void);

// Runs one tick with the buttons of word held. A button that the tick
// before did not hold counts as pressed.
void Th08Play_Tick(uint16_t word);

// Runs count ticks without input.
void Th08Play_Run(int32_t count);

// Runs a tick with word held, then a tick without input.
void Th08Play_Press(uint16_t word);
