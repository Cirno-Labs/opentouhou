#pragma once

// Counts emulated PC-98 VSyncs and resumes frame, key and music waits.
// The program supplies host pacing and the music position.

#include "pc98/vsync.h"

typedef struct {
    uint16_t count1;
    uint16_t count2;
    uint64_t edges;
} VSYNC_COUNTERS;

// The VSync counters, which Wait_VSync advances and the waits clear.
extern const VSYNC_COUNTERS *const g_WaitVSync;

typedef enum {
    WAIT_READY,
    WAIT_DELAY,
    WAIT_MEASURE,
} WAIT_KIND;

typedef struct {
    WAIT_KIND kind;
    uint16_t frames;
    uint16_t measure;
    bool music;
} WAIT;

void Wait_BeginApplication(void);

// Clears program counters while keeping the edge serial and host phase.
void Wait_BeginProgram(void);

// Reports a due VSync without counting it, so hooks sample the state first.
bool Wait_HostTick(void);

void Wait_VSync(void);

// Restarts the shared delay and battle-frame counter.
void Wait_ResetFrame(void);

// Returns count1, the VSyncs since the last Wait_ResetFrame.
uint16_t Wait_Frames(void);

// Captures the current edge serial.
void Wait_BeginEdge(VSYNC_WAIT *wait);

// Reports whether a VSync has come since Wait_BeginEdge, whatever the
// counters hold.
bool Wait_EdgeReady(const VSYNC_WAIT *wait);
void Wait_Cancel(WAIT *wait);
void Wait_Delay(WAIT *wait, uint16_t frames);

// Keeps the frame counter while music is active; resets it for fallback delay.
void Wait_Measure(
    WAIT *wait, uint16_t measure, bool music, uint16_t fallback_frames);

// Reports whether the wait is over; a zeroed wait is.
bool Wait_Ready(WAIT *wait);

// Reports whether a measure wait is over, as Wait_Ready does for the other
// kinds. measure is a recorded or deterministic driver observation, never a
// device-thread reading.
bool Wait_MeasureReady(WAIT *wait, uint16_t measure);
