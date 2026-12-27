#pragma once

#include "replay/th095/harness.h"

#include <stdint.h>

// Samples retail 1.02a's state after a calc, one value per column of
// g_Th095Harness, as Th095Native_Sample does for the native game.
void Th095Retail_Sample(void *context, uint32_t *row);
