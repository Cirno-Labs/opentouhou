#pragma once

// Counts original reference VSyncs and resumes frame, key and music waits.
// Host pacing and music observations are supplied by the caller.

#include "pc98/vsync.h"

typedef struct {
    VSYNC_CLOCK phase;
    uint64_t edges;
    uint16_t count1;
    uint16_t count2;
} WAIT_CLOCK;

typedef enum {
    WAIT_READY,
    WAIT_DELAY,
    WAIT_KEY,
    WAIT_MEASURE,
} WAIT_KIND;

typedef struct {
    WAIT_KIND kind;
    uint16_t frames;
    uint16_t measure;
    bool sampled;
    bool music;
    bool released;
} WAIT;

void Wait_BeginApplication(WAIT_CLOCK *clock);

// Clears program counters while keeping the edge serial and host phase.
void Wait_BeginProgram(WAIT_CLOCK *clock);

// Reports a due reference edge without delivering it, so hooks sample first.
bool Wait_HostTick(WAIT_CLOCK *clock);

void Wait_VSync(WAIT_CLOCK *clock);

// Restarts the shared delay and battle-frame counter.
void Wait_ResetFrame(WAIT_CLOCK *clock);
void Wait_Cancel(WAIT *wait);
void Wait_Delay(WAIT *wait, WAIT_CLOCK *clock, uint16_t frames);
void Wait_Key(WAIT *wait, WAIT_CLOCK *clock);

// Keeps the frame counter while music is active; resets it for fallback delay.
void Wait_Measure(
    WAIT *wait, WAIT_CLOCK *clock, uint16_t measure, bool music,
    uint16_t fallback_frames);

// Samples key release/press at each edge; measure is a recorded or
// deterministic driver observation, never a device-thread reading.
bool Wait_Ready(WAIT *wait, WAIT_CLOCK *clock, bool key, uint16_t measure);
