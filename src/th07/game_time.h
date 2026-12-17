#pragma once

// Holds the speed of timers and movement, what they advance by per
// calculation: 1 at full speed, less while ECL slows the game.

// Stops timers and movement, as the original's start-up does: its speed
// is 0 until the title sets it, so the scripts that start as the game
// loads take their first step without time passing.
void GameTime_Reset(void);

// Runs timers and movement at full speed.
void GameTime_Resume(void);

// Runs timers and movement at speed per calculation.
void GameTime_SlowDown(float speed);

float GameTime_GetSpeed(void);
