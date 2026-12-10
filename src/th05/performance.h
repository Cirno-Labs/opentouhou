#pragma once

#include "core/base/types.h"

// Tracks MAIN's performance value, the hidden rank that raises bullet
// density as the player does well. Each rank fixes the start value and
// the bounds. The value survives stage changes until End.

// Starts the performance value for rank 0..4 (Easy to Extra). Demos 1
// to 4 play Lunatic and demo 5 plays Extra.
void Performance_Begin(uint8_t rank);

// Stops tracking and clears the value.
void Performance_End(void);

// Adds with byte wrap, then applies the unsigned upper bound.
void Performance_Raise(int8_t amount);

// Subtracts with byte wrap, then applies the signed lower bound.
void Performance_Lower(int8_t amount);

// Returns the current performance value.
uint8_t Performance_GetValue(void);

// Caps performance at 38 before lowering it by four on a miss.
void Performance_RecordMiss(void);

// Scales a bullet or laser speed by performance: half the speed plus half
// times the value over 32, wrapped to a byte, then kept in 8..128.
uint8_t Performance_TuneSpeed(uint8_t speed);
