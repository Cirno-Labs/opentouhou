#pragma once

#include "core/base/types.h"

// Generates PMD's per-note vibrato and tremolo sweep, delayed and
// looping over a period.

typedef struct {
    uint16_t value;
    uint8_t delay;
    uint8_t speed;
    uint8_t delta;
    uint8_t period;
    uint8_t initial_delay;
    uint8_t initial_speed;
    uint8_t initial_delta;
    uint8_t initial_period;
    uint8_t wave;
    uint8_t depth;
    uint8_t depth_counter;
    uint8_t depth_interval;
    uint8_t depth_count;
    uint8_t initial_depth_count;
} PMD_LFO;

// Clears lfo, which then evolves as it does in KAJA's PMD. Waves 0 to 3
// are triangle, saw, square and random. Wave 4 is a triangle without
// period doubling, wave 5 a nonlinear triangle and wave 6 a one-shot.
void PmdLfo_Init(PMD_LFO *lfo);

// Clears the value and reloads the counters. The depth, the rate and the
// controls stay.
void PmdLfo_Reset(PMD_LFO *lfo);

// Sets the delay, speed, delta and period from the four bytes of command
// F2, then resets.
void PmdLfo_Configure(PMD_LFO *lfo, const uint8_t parameters[4]);

// Replaces flag bits 2..0 from an F1 byte and resets. Returns the new
// flags.
uint8_t PmdLfo_Switch(PMD_LFO *lfo, uint8_t flags, uint8_t command);

// Counts down a pending delay. Without one, it runs one update, or
// timer_delta updates when timer_sync is set; timer_delta is the wrapping
// Timer A difference. Returns whether the value changed.
bool PmdLfo_Step(
    PMD_LFO *lfo, bool timer_sync, uint8_t timer_delta, uint16_t *random_seed);
