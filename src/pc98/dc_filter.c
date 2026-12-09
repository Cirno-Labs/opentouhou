#include "pc98/dc_filter.h"

float DcFilter_Apply(DC_FILTER *const filter, const float input)
{
    const float filtered =
        input - filter->previous_input + 0.99738543f * filter->previous_output;
    filter->previous_input = input;
    filter->previous_output = filtered;
    return filtered;
}
