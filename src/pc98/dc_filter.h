#pragma once

#include "core/base/types.h"

// Removes the DC offset from one channel of the PC-98 sound output with a
// one-pole high-pass filter.

// Holds one channel's previous input and output. A zeroed filter starts at
// rest.
typedef struct {
    float previous_input;
    float previous_output;
} DC_FILTER;

// Returns the filtered sample for input and advances the filter.
float DcFilter_Apply(DC_FILTER *filter, float input);
