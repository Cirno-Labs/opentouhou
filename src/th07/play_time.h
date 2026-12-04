#pragma once

// Tracks the run_* and play_* times of a PLAY_STATS_RECORD, as
// App::AddPlayTime and App::AddTotalPlayTime do, from the wall clock that
// shell/game's requests.h gives, never from the simulation.

#include "th07/saves.h"

#include <stdint.h>

// Holds the wall clock milliseconds that the functions below last
// measured from.
typedef struct {
    uint64_t run_tick;
    uint64_t play_tick; // 0 while the play clock is stopped
} PLAY_CLOCK;

// Adds the time since the last call to the game's run time, which the
// original counts from the program's start.
void PlayTime_AddRun(PLAY_CLOCK *clock, PLAY_STATS_RECORD *stats);

// Adds the time since the last call or restart to the game's played time.
void PlayTime_Add(PLAY_CLOCK *clock, PLAY_STATS_RECORD *stats);

// Restarts the played time clock to now, without adding.
void PlayTime_Restart(PLAY_CLOCK *clock);

// Stops the played time clock.
void PlayTime_Stop(PLAY_CLOCK *clock);
