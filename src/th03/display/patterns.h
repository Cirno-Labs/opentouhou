#pragma once

// Exposes masks compiled into MAIN.EXE. Rows run from top to bottom.

#include <stdint.h>

// Returns eight rows of an 8-pixel score digit, bit 7 leftmost.
const uint8_t *Patterns_GetScoreDigit(uint8_t digit);

// Returns four 32-pixel rows, bit 31 leftmost, for cel 0 or 1 and
// preshift 0..15. Transfer cels retain their distinct dots at 6 and 14.
const uint32_t *Patterns_GetShiftedPellet(uint8_t cel, uint8_t preshift);
