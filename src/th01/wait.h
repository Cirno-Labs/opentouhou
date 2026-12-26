#pragma once

// VSync counters and the multi-frame waits built on them: VSyncs, a scroll line
// set at the next VSync, or host ticks.

#include "pc98/vsync.h"

typedef struct {
    uint16_t count1;
    uint16_t count2;
    uint64_t edges;
} VSYNC_COUNTERS;

extern const VSYNC_COUNTERS *const g_WaitVSync;

typedef enum {
    WAIT_READY,
    WAIT_DELAY,
    WAIT_SCROLL,
    WAIT_TICKS,
} WAIT_KIND;

// One suspended wait of the original's blocking code. Zero is over.
typedef struct {
    WAIT_KIND kind;
    VSYNC_WAIT edge;
    uint16_t frames;
    int16_t scroll;
    uint64_t since;
    uint8_t ticks;
} WAIT;

// Clears both counters, the edge serial and the host phase, and unmasks.
void Wait_BeginApplication(void);

// Starts a new program's counters at one, for the interrupt the old program
// left latched, and unmasks; keeps the edge serial.
void Wait_BeginProgram(void);

// Starts a host tick and reports a due VSync without counting it, so hooks
// sample the state first.
bool Wait_HostTick(void);

// Reports whether Wait_VSync ran since Wait_HostTick, which means the scenes
// step this tick.
bool Wait_TickEdge(void);

// Counts one VSync this host tick; while masked, only the edge serial advances.
void Wait_VSync(void);

// Masks or unmasks the VSync interrupt, as the original's switch fade does.
void Wait_Mask(bool masked);

// Restarts count1, so that Wait_DelayReady counts from the current frame.
void Wait_ResetFrame(void);

// Returns count1, the VSyncs since the last Wait_ResetFrame.
uint16_t Wait_Frames(void);

// Returns the host ticks since the application began.
uint64_t Wait_HostTicks(void);

// Captures the current edge serial.
void Wait_BeginEdge(VSYNC_WAIT *wait);

// Reports whether a VSync has come since Wait_BeginEdge, whatever the counters.
bool Wait_EdgeReady(const VSYNC_WAIT *wait);

// Reports whether count1 has reached frames, comparing as unsigned. Clears
// count1 only on success; zero frames succeed at once.
bool Wait_DelayReady(uint16_t frames);

// Waits frames VSyncs, polled as Wait_DelayReady.
void Wait_Delay(WAIT *wait, uint16_t frames);

// Sets the scroll line at the next VSync edge.
void Wait_Scroll(WAIT *wait, int16_t line);

// Waits ticks host ticks.
void Wait_Ticks(WAIT *wait, uint8_t ticks);

// Reports whether the wait is over; once over, it stays over. A zeroed wait
// counts as over.
bool Wait_Ready(WAIT *wait);

// Reports whether no wait is armed, without polling.
bool Wait_Idle(const WAIT *wait);
