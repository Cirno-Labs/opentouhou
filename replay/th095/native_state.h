#pragma once

#include "replay/th095/harness.h"

#include <stdint.h>

// Samples the native game's state after a calc, one value per column of
// g_Th095Harness.
void Th095Native_Sample(void *context, uint32_t *row);
