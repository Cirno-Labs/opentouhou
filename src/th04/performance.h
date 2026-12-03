#pragma once

#include "core/base/types.h"

// Starts MAIN's performance state for rank 0..4. Demos use Hard.
// Retains performance across stage changes and continues until End.
void Performance_Begin(uint8_t rank);
void Performance_End(void);

// Adds with byte wrap, then applies the unsigned upper bound.
void Performance_Raise(int8_t amount);

// Subtracts with byte wrap, then applies the signed lower bound.
void Performance_Lower(int8_t amount);

uint8_t Performance_GetValue(void);

// Caps performance at 21 before lowering it by four on a miss.
void Performance_RecordMiss(void);
