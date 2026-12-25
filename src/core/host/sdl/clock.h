#pragma once

#include "core/host/table.h"

#include <stdint.h>

// Paces the game's ticks against the wall clock and measures their rate,
// for the host's own clock, which core/host/sdl/run advances once per
// display frame.

// Converts wall-clock time into a whole number of fixed-length ticks,
// without rounding error at any rate. The fields are private.

typedef struct {
    uint64_t rate;
    int max_ticks;
    uint64_t last_ns;
    uint64_t pending;
    bool started;
} CLOCK;

// Measures how many ticks run per second of wall time, over periods of at
// least half a second, as the original games measure their frame rate. The
// fields are private.

typedef struct {
    uint64_t start_ns;
    int32_t ticks;
    bool started;
} TICK_RATE;

// Prepares a clock for rate ticks per second. One call to Clock_Advance
// returns at most max_ticks and drops the time beyond, so the game slows
// down instead of catching up.
void Clock_Init(CLOCK *clock, int rate, int max_ticks);

// Returns how many ticks are due at time now_ns. The first call starts the
// clock and returns 0.
int Clock_Advance(CLOCK *clock, uint64_t now_ns);

// Returns the time in nanoseconds until the next tick is due.
uint64_t Clock_NsUntilNextTick(const CLOCK *clock);

// Adds ticks that run at time now_ns. Returns whether half a second or
// more passed since the period started, and then writes the ticks per
// second of the period into rate and starts the next period.
bool TickRate_Add(
    TICK_RATE *meter, int32_t ticks, uint64_t now_ns, float *rate);

// Starts the host's clock at HOST_TICK_RATE and notes the wall clock of
// the start, which SdlHost_GetStartTime returns.
void SdlHost_StartClock(void);

// Runs the game at rate ticks per second instead of HOST_TICK_RATE, from
// now on, such as slowly to show the blending between ticks.
void SdlHost_SetTickRate(int rate);

// Returns how many ticks are due now, as Clock_Advance counts them, and
// adds them to the measurement of the tick rate.
int SdlHost_AdvanceClock(void);

// Hides the tick rate measured since the tick before from the ticks after
// this one.
void SdlHost_ClearTickRate(void);

// Returns how far the time since the last tick goes toward the next one,
// from 0 to 1.
float SdlHost_GetTickProgress(void);

// Returns the time in nanoseconds until the next tick is due.
uint64_t SdlHost_GetNsUntilNextTick(void);

// Returns the wall clock in microseconds when the host's clock started.
uint64_t SdlHost_GetStartTime(void);

// Returns whether the SDL host measured the tick rate since the tick before,
// and writes the rate, in ticks per second, into out, as HOST's
// get_tick_rate does.
bool SdlHost_GetTickRate(float *out);

// Returns the wall clock in milliseconds, from an unspecified start.
uint64_t SdlHost_GetWallClock(void);

// Returns the date and time, in seconds since 1970-01-01 UTC, as time()
// does.
int64_t SdlHost_GetDate(void);
