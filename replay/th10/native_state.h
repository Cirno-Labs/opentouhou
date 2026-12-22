#pragma once

#include "replay/th10/harness.h"

#include <stdint.h>

// Samples the native game's state after a calc, one value per column of
// g_Th10Harness.
void Th10Native_Sample(void *context, uint32_t *row);
