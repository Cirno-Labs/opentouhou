#pragma once

// Holds the speed of the timers, what they advance by per calculation:
// 1 at full speed, 0 while title initialization holds them. Holds also whether
// an enemy script stops the gameplay timers.

// Runs timers at full speed.
void GameTime_Resume(void);

// Runs timers at speed per calculation.
void GameTime_SlowDown(float speed);

float GameTime_GetSpeed(void);

// Stops or restarts the gameplay timers.
void GameTime_Freeze(bool frozen);

bool GameTime_IsFrozen(void);
