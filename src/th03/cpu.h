#pragma once

// Owns CPU movement frames, safety thresholds and dodge strategies.
// Player owns its hit and weapon state; Collision retains the last hit.

#include "th03/random.h"

#include "pc98/zun/math16.h"

typedef struct {
    const MATH16_VECTOR *boss_target;
    uint16_t result_frame;
    uint16_t gauge_charged;
    int16_t palette_tone;
    bool protected;
    bool hit;
} CPU_INPUT;

typedef struct {
    uint8_t formation;
    bool bomb;
    bool hit;
} CPU_ACTION;

void Cpu_Init(void);

// Resets both movement frames, keeping strategies and collision position.
void Cpu_BeginRound(const uint16_t safety_frames[2]);
void Cpu_ResetFrame(uint8_t player);

// Advances one unlocked CPU step, including its frame increment, real
// movement and collision queries. Consumes the shared target marker for
// the caller's shot cadence. Returns a Bomb request; does not execute it.
CPU_ACTION Cpu_Update(uint8_t player, RANDOM *random, CPU_INPUT input);
