#pragma once

#include "replay/th08/harness.h"

#include <stdint.h>

// Samples the native game's state after a calc, one value per column of
// g_Th08Harness.
void Th08Native_Sample(void *context, uint32_t *row);
