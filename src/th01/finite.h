#pragma once

#include "core/base/types.h"

// Represents a finite value as significand * 2^exponent. Arithmetic rounds to
// 64 significant bits, then a store rounds again to binary64, as TH01's x87
// math does; no NaNs or infinities.
typedef struct {
    uint64_t significand;
    int32_t exponent;
    bool negative;
} FINITE;

FINITE Finite_FromDouble(double value);
FINITE Finite_Add(FINITE a, FINITE b);
FINITE Finite_Multiply(FINITE a, FINITE b);
FINITE Finite_Negate(FINITE value);

// Divides by two exactly, without a binary64 store.
FINITE Finite_Half(FINITE value);
double Finite_ToDouble(FINITE value);

// Truncates toward zero and wraps to 16 bits. The magnitude must be below
// 2^63.
int16_t Finite_ToPixel(FINITE value);
