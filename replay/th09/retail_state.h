#pragma once

#include "replay/th09/harness.h"

#include <stdint.h>

// Samples retail 1.50a's state after a calc, one value per column of
// g_Th09Harness, as Th09Native_Sample does for the native game.
void Th09Retail_Sample(void *context, uint32_t *row);
