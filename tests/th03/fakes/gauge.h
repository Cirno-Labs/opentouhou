#pragma once

// A fake th03/gauge.c. Each call logs its name with Fake_Called.
// Gauge_ReleaseCharge counts in fake_Gauge, keeps its arguments and
// returns fake_Gauge.released; the other queries and g_Gauges stay zero.

#include "th03/gauge.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint16_t released;
    size_t releases;
    uint16_t charged;
    uint16_t available;
} FAKE_GAUGE;

extern FAKE_GAUGE fake_Gauge;
