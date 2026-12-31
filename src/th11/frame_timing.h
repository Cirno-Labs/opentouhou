#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Measures the frame rate once a second, sums the run's frames for the
// slowdown rate and holds the clock in seconds.

typedef struct {
    // Counts seconds since the host's clock origin.
    double clock_seconds;
    // Holds the clock time at which the current one-second window began.
    double sample_time;
    // Sums the frames shown over the run, at most 60 a second.
    double elapsed;
    // Sums 60 frames for each second of the run.
    double limit;
    // Counts the frames of the current window.
    uint32_t frames;
    // Counts the windows in a row that ran above 65 frames a second.
    int32_t fast_windows;
    // Holds the frame rate of the last window.
    float fps;
} FRAME_TIMING;

extern const FRAME_TIMING *const g_FrameTiming;

// Gives frame timing access to gameplay's flags.
typedef struct {
    // Points to the gameplay flags word.
    const uint32_t *flags;
    // Clears the bits of mask in the gameplay flags.
    void (*clear_flags)(uint32_t mask);
} FRAME_TIMING_GAME;

// Clears the windows and the run totals, and detaches gameplay. Keeps the
// clock and its origin.
void FrameTiming_Reset(void);

// Sets the clock from a frame's time, in microseconds since origin. A new
// origin replaces the old one, and a frame earlier than the origin
// becomes the origin.
void FrameTiming_LatchClock(
    uint64_t frame_microseconds, uint64_t origin_microseconds);

// Attaches gameplay and clears the run totals. game and what it points to
// must stay valid until detached. Null detaches and keeps the totals. A
// game with a null member is an error and changes nothing.
RESULT FrameTiming_SetGame(const FRAME_TIMING_GAME *game);

// Adds frames to the current window, first closing the window if a second
// has passed. Closing a window sets fps and clears gameplay flag 0x80. It
// adds to the run totals only while flags 0x04 and 0x10 are clear.
void FrameTiming_Update(uint32_t frames);
