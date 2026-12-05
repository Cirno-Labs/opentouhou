#pragma once

// Uses the shared ordinal 24 kHz cadence: phase zero first fires on host
// tick two. Replay comparisons must use the same epoch. This does not model
// CPU or IRQ latency. Physical edges remain distinct from counted IRQs.

#include "pc98/vsync.h"

typedef struct {
    VSYNC_CLOCK phase;
    uint64_t edges;
    uint64_t ticks;
    uint16_t count1;
    uint16_t count2;
    uint16_t accumulator;
    uint16_t increment;
    bool active;
} WAIT_CLOCK;

typedef enum {
    WAIT_READY,
    WAIT_DELAY,
    WAIT_COUNTER,
    WAIT_EDGE,
    WAIT_TICK,
} WAIT_KIND;

typedef struct {
    WAIT_KIND kind;
    uint16_t threshold;
    uint16_t count;
    uint64_t edge;
    uint64_t tick;
} WAIT;

void Wait_Init(WAIT_CLOCK *clock);

// Clears both counters and preserves physical phase and cadence accumulator.
void Wait_Begin(WAIT_CLOCK *clock, uint16_t increment);
void Wait_End(WAIT_CLOCK *clock);
bool Wait_HostTick(WAIT_CLOCK *clock);

// Counts one physical edge and reports whether the IRQ advanced counters.
bool Wait_VSync(WAIT_CLOCK *clock);
void Wait_ResetCount(WAIT_CLOCK *clock);

// Clears only the stage-setup counter, preserving cadence and count1.
void Wait_ResetCount2(WAIT_CLOCK *clock);

void Wait_Delay(WAIT *wait, WAIT_CLOCK *clock, uint16_t frames);

// Chooses IRQ-counter or physical-edge waiting at entry, without resetting
// either counter. Changing IRQ ownership does not change this choice.
void Wait_Next(WAIT *wait, const WAIT_CLOCK *clock);

// Waits for the next host tick, edge or not: a raw key loop that spins
// without waiting on the IRQ sees each tick's keys once, after its edge.
void Wait_Poll(WAIT *wait, const WAIT_CLOCK *clock);
bool Wait_IsReady(const WAIT *wait, const WAIT_CLOCK *clock);
