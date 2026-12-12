#pragma once

#include "replay/th09/harness.h"

#include <stdint.h>

// Samples the native game's state after a calc, one value per column of
// g_Th09Harness.
void Th09Native_Sample(void *context, uint32_t *row);
