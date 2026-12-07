#pragma once

// Uses the shared ordinal 24 kHz cadence: phase zero first fires on host
// tick two. Replay comparisons must use the same epoch. This does not model
// CPU or IRQ latency. Physical edges remain distinct from counted IRQs.

#include "pc98/vsync.h"

typedef struct {
    uint16_t count1;
    uint16_t count2;
    uint64_t edges;
    // Host ticks since the application began.
    uint64_t ticks;
    VSYNC_CLOCK phase;
    // The cadence that drops IRQs: each edge adds increment, and only one
    // that carries out of 16 bits counts.
    uint16_t accumulator;
    uint16_t increment;
    // The program has installed its VSync handler.
    bool active;
} VSYNC_COUNTERS;

typedef enum {
    WAIT_READY,
    WAIT_DELAY,
    WAIT_COUNTER,
    WAIT_EDGE,
    WAIT_TICKS,
} WAIT_KIND;

typedef struct {
    WAIT_KIND kind;
    uint16_t frames;
    // count1 when a counter wait began.
    uint16_t count;
    VSYNC_WAIT edge;
    uint64_t since;
    uint8_t ticks;
} WAIT;

// The VSync counters, which only the Wait_* verbs change.
extern const VSYNC_COUNTERS *const g_WaitVSync;

// Clears the counters, the edge serial and the host phase.
void Wait_BeginApplication(void);

// Installs the program's VSync handler with its cadence increment and
// clears both counters, keeping the host phase and the accumulator.
void Wait_BeginProgram(uint16_t increment);

// Removes the program's VSync handler; edges still count.
void Wait_EndProgram(void);

// Reports a due VSync without counting it, so hooks sample the state first.
bool Wait_HostTick(void);

// Counts one physical edge and reports whether the IRQ advanced counters.
bool Wait_VSync(void);

// Restarts count1, so that a delay counts from the current frame.
void Wait_ResetFrame(void);

// Clears only the stage-setup counter, preserving cadence and count1.
void Wait_ResetCount2(void);

// Returns count1, the VSyncs since the last Wait_ResetFrame.
uint16_t Wait_Frames(void);

// Captures the current edge serial.
void Wait_BeginEdge(VSYNC_WAIT *wait);

// Reports whether a VSync has come since Wait_BeginEdge, whatever the
// counters hold.
bool Wait_EdgeReady(const VSYNC_WAIT *wait);

// Returns count2, the VSyncs since the last Wait_ResetCount2.
uint16_t Wait_Count2(void);

// Returns the host ticks since the application began.
uint64_t Wait_HostTicks(void);

// Waits frames VSyncs; clears count1 even for zero frames.
void Wait_Delay(WAIT *wait, uint16_t frames);

// Waits for the next VSync. Chooses IRQ-counter or physical-edge waiting at
// entry, without resetting either counter. Changing IRQ ownership does not
// change this choice.
void Wait_Edge(WAIT *wait);

// Waits ticks host ticks, edge or not: a raw key loop that spins without
// waiting on the IRQ sees each tick's keys once, after its edge.
void Wait_Ticks(WAIT *wait, uint8_t ticks);

// Reports whether the wait is over; a zeroed wait is.
bool Wait_Ready(WAIT *wait);
