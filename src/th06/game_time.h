#pragma once

// Holds the step by which timers advance per calculation: 1 at full
// speed, 0 while title initialization holds them.

// Runs timers at full speed.
void GameTime_Resume(void);

// Runs timers at step per calculation.
void GameTime_SlowDown(float step);

float GameTime_Step(void);
