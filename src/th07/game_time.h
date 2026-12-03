#pragma once

// Holds the step by which timers and movement advance per calculation:
// 1 at full speed, less while ECL slows the game.

// Runs timers and movement at full speed.
void GameTime_Resume(void);

// Runs timers and movement at step per calculation.
void GameTime_SlowDown(float step);

float GameTime_Step(void);
