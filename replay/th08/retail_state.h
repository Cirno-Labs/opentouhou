#pragma once

#include "replay/th08/harness.h"

#include <stdint.h>

// Samples retail 1.00d's state after a calc, one value per column of
// g_Th08Harness, as Th08Native_Sample does for the native game.
void Th08Retail_Sample(void *context, uint32_t *row);
