#pragma once

#include <stdint.h>

// Samples retail th11's state after a calc into row, one value per column
// of g_Th11Harness.
void Th11Retail_Sample(void *context, uint32_t *row);
