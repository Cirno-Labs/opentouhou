#pragma once

#include <stdint.h>

// Samples the native game's state after a calc into row, one value per
// column of g_Th11Harness.
void Th11Native_Sample(void *context, uint32_t *row);
