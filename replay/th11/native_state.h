#pragma once

#include <stdint.h>

// Samples the implemented foundation columns at a calculation boundary.
// The caller provides TH11_COLUMN_COUNT words.
void Th11Native_Sample(void *context, uint32_t *row);
