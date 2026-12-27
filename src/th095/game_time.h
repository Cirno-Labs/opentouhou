#pragma once

// Holds the speed of timers and movement, what they advance by per
// calculation: 1 at full speed, less while the camera, ECL or a miss slows
// the game.

// Runs timers and movement at full speed.
void GameTime_Resume(void);

// Runs timers and movement at speed per calculation.
void GameTime_SlowDown(float speed);

float GameTime_GetSpeed(void);
