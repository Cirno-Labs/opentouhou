#pragma once

// Measures wall clock time for the play statistics, from the SDL host's
// requests.h; th07/game_time.h steps the simulation instead.

#include <stdint.h>

// Holds the wall clock milliseconds that the timer measures from. A zeroed
// timer is stopped: it measures from the wall clock's start.
typedef struct {
    uint64_t start;
} GAME_TIMER;

// Starts timer at now.
void GameTimer_Start(GAME_TIMER *timer);

// Stops timer, so that it measures from the wall clock's start.
void GameTimer_Stop(GAME_TIMER *timer);

// Returns the milliseconds since timer's start, and starts it again at now.
// A wall clock that went backward measures from its start.
uint64_t GameTimer_Measure(GAME_TIMER *timer);
