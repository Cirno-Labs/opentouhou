#pragma once

// Owns the twelve enemy hit circles. Their cursor and active animations
// survive round retries; positions capture the foreground shift at spawn.

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

void Effects_Init(void);
void Effects_AddHit(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);
void Effects_Update(void);

// Draws the current circles from EN2.PI, 640x48, without changing state.
void Effects_Draw(const PI_IMAGE *frame, uint16_t result_frame);
