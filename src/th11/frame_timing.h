#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Owns sampled FPS windows, run timing and the cached process-relative clock.
// Borrows live gameplay flags only while an actual gameplay owner exists.

typedef struct {
    double clock_seconds;
    double sample_time;
    double elapsed;
    double limit;
    uint32_t frames;
    int32_t fast_windows;
    float fps;
} FRAME_TIMING;

extern const FRAME_TIMING *const g_FrameTiming;

typedef struct {
    const uint32_t *flags;
    void (*clear_flags)(uint32_t mask);
} FRAME_TIMING_GAME;

// Clears timing windows and run totals and detaches gameplay. Retains the
// process-clock origin and cached seconds across soft resets.
void FrameTiming_Reset(void);

// Caches seconds from sampled microseconds after integer subtraction. A new
// host origin replaces the origin; an earlier frame lowers it to that frame.
void FrameTiming_LatchClock(
    uint64_t frame_microseconds, uint64_t origin_microseconds);

// Borrows a live view with both references required and clears run totals.
// Requires the view and its references to remain valid until detached.
// Null detaches without clearing totals. Invalid views leave state unchanged.
// Gameplay creation binds its flags and mutator.
RESULT FrameTiming_SetGame(const FRAME_TIMING_GAME *game);

// Settles a sampled second before adding logical frames, with unsigned wrap.
// Clears gameplay's 0x80 flag each sampled second. The 0x04 and 0x10 flags
// suspend run totals without suspending sampling or flag clearing.
void FrameTiming_Update(uint32_t frames);
