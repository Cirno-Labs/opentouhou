#pragma once

#include "replay/th10/harness.h"

#include <stdint.h>

// Samples retail 1.00a's state after a calc, one value per column of
// g_Th10Harness, as Th10Native_Sample does for the native game.
void Th10Retail_Sample(void *context, uint32_t *row);
